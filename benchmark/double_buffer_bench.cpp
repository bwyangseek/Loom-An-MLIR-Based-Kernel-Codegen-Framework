#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

struct Options {
  std::size_t tiles = 16;
  std::size_t elements = 65536;
  int rounds = 4;
  int copyDelayUs = 1000;
  int computeDelayUs = 1000;
};

std::size_t parseSize(const char *text, const char *option) {
  try {
    return std::stoull(text);
  } catch (...) {
    throw std::runtime_error(std::string("invalid value for ") + option);
  }
}

int parseInt(const char *text, const char *option) {
  try {
    return std::stoi(text);
  } catch (...) {
    throw std::runtime_error(std::string("invalid value for ") + option);
  }
}

Options parseOptions(int argc, char **argv) {
  Options options;
  for (int index = 1; index < argc; ++index) {
    std::string option = argv[index];
    if (option == "--native") {
      options.copyDelayUs = 0;
      options.computeDelayUs = 0;
      continue;
    }
    if (index + 1 == argc)
      throw std::runtime_error("missing value for " + option);
    const char *value = argv[++index];
    if (option == "--tiles")
      options.tiles = parseSize(value, "--tiles");
    else if (option == "--elements")
      options.elements = parseSize(value, "--elements");
    else if (option == "--rounds")
      options.rounds = parseInt(value, "--rounds");
    else if (option == "--copy-us")
      options.copyDelayUs = parseInt(value, "--copy-us");
    else if (option == "--compute-us")
      options.computeDelayUs = parseInt(value, "--compute-us");
    else
      throw std::runtime_error("unknown option: " + option);
  }

  if (options.tiles < 2 || options.elements == 0 || options.rounds < 1 ||
      options.copyDelayUs < 0 || options.computeDelayUs < 0)
    throw std::runtime_error("options must be positive and tiles must be >= 2");
  return options;
}

void copyTile(const std::vector<float> &source, std::vector<float> &buffer,
              std::size_t tile, const Options &options) {
  const float *begin = source.data() + tile * options.elements;
  std::memcpy(buffer.data(), begin, options.elements * sizeof(float));
  if (options.copyDelayUs)
    std::this_thread::sleep_for(std::chrono::microseconds(options.copyDelayUs));
}

void computeTile(const std::vector<float> &buffer, std::vector<float> &output,
                 std::size_t tile, const Options &options) {
  float *destination = output.data() + tile * options.elements;
  for (std::size_t element = 0; element < options.elements; ++element) {
    float value = buffer[element];
    for (int round = 0; round < options.rounds; ++round)
      value = value * 1.00001F + static_cast<float>(round + 1) * 0.0001F;
    destination[element] = value;
  }
  if (options.computeDelayUs)
    std::this_thread::sleep_for(
        std::chrono::microseconds(options.computeDelayUs));
}

double runBaseline(const std::vector<float> &source, std::vector<float> &output,
                   const Options &options) {
  std::vector<float> buffer(options.elements);
  auto start = Clock::now();
  for (std::size_t tile = 0; tile < options.tiles; ++tile) {
    copyTile(source, buffer, tile, options);
    computeTile(buffer, output, tile, options);
  }
  return std::chrono::duration<double, std::milli>(Clock::now() - start)
      .count();
}

double runPipelined(const std::vector<float> &source,
                    std::vector<float> &output, const Options &options) {
  std::vector<float> buffers[2] = {std::vector<float>(options.elements),
                                   std::vector<float>(options.elements)};

  std::mutex mutex;
  std::condition_variable requestAvailable;
  std::condition_variable copyCompleted;
  bool ready = false;
  bool stop = false;
  bool hasRequest = false;
  bool requestDone = false;
  std::size_t requestedTile = 0;

  std::thread copyWorker([&] {
    std::unique_lock<std::mutex> lock(mutex);
    ready = true;
    copyCompleted.notify_one();
    while (true) {
      requestAvailable.wait(lock, [&] { return hasRequest || stop; });
      if (stop)
        return;

      std::size_t tile = requestedTile;
      hasRequest = false;
      lock.unlock();
      copyTile(source, buffers[tile % 2], tile, options);
      lock.lock();
      requestDone = true;
      copyCompleted.notify_one();
    }
  });

  {
    std::unique_lock<std::mutex> lock(mutex);
    copyCompleted.wait(lock, [&] { return ready; });
  }

  auto start = Clock::now();
  copyTile(source, buffers[0], 0, options);

  for (std::size_t tile = 0; tile < options.tiles; ++tile) {
    if (tile + 1 < options.tiles) {
      std::lock_guard<std::mutex> lock(mutex);
      requestedTile = tile + 1;
      requestDone = false;
      hasRequest = true;
      requestAvailable.notify_one();
    }

    computeTile(buffers[tile % 2], output, tile, options);
    if (tile + 1 < options.tiles) {
      std::unique_lock<std::mutex> lock(mutex);
      copyCompleted.wait(lock, [&] { return requestDone; });
    }
  }

  double elapsed =
      std::chrono::duration<double, std::milli>(Clock::now() - start).count();
  {
    std::lock_guard<std::mutex> lock(mutex);
    stop = true;
    requestAvailable.notify_one();
  }
  copyWorker.join();
  return elapsed;
}

} // namespace

int main(int argc, char **argv) {
  try {
    Options options = parseOptions(argc, argv);
    const std::size_t totalElements = options.tiles * options.elements;
    std::vector<float> source(totalElements);
    std::vector<float> baselineOutput(totalElements);
    std::vector<float> pipelineOutput(totalElements);

    for (std::size_t index = 0; index < source.size(); ++index)
      source[index] = static_cast<float>((index * 17) % 251) / 251.0F;

    double baselineMs = runBaseline(source, baselineOutput, options);
    double pipelinedMs = runPipelined(source, pipelineOutput, options);

    float maxError = 0.0F;
    double checksum = 0.0;
    for (std::size_t index = 0; index < totalElements; ++index) {
      maxError = std::max(
          maxError, std::abs(baselineOutput[index] - pipelineOutput[index]));
      checksum += pipelineOutput[index];
    }

    std::cout << "Loom double-buffer benchmark\n"
              << "mode="
              << ((options.copyDelayUs || options.computeDelayUs)
                      ? "synthetic-engine-latency"
                      : "native")
              << " tiles=" << options.tiles
              << " elements_per_tile=" << options.elements << '\n'
              << std::fixed << std::setprecision(3)
              << "baseline_ms=" << baselineMs << '\n'
              << "pipelined_ms=" << pipelinedMs << '\n'
              << "speedup=" << baselineMs / pipelinedMs << "x\n"
              << "max_error=" << maxError << '\n'
              << "checksum=" << checksum << '\n';

    if (maxError != 0.0F) {
      std::cerr << "verification=FAIL\n";
      return 1;
    }
    std::cout << "verification=PASS\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "error: " << error.what() << '\n';
    return 2;
  }
}
