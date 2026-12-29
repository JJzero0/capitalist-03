#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <thread>
#include <utility>
#include <vector>

namespace capitalist
{
inline int parallel_worker_count(std::size_t count, std::size_t min_per_thread)
{
	if (count < min_per_thread * 2)
	{
		return 1;
	}
	const unsigned int hw = std::thread::hardware_concurrency();
	const int max_threads = (hw > 1u) ? static_cast<int>(std::min(hw, 16u)) : 1;
	if (max_threads <= 1)
	{
		return 1;
	}
	const std::size_t by_work = count / std::max<std::size_t>(1, min_per_thread);
	return static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(max_threads), by_work));
}

// Static-partition parallel_for over [0, count) using pure C++20 std::thread.
// Joins all worker threads before returning (zero VCOMP140.DLL dependency, 100% DLL hot-reload safe).
template <typename RangeFn>
inline void parallel_for_range(std::size_t count, std::size_t min_per_thread, RangeFn&& fn)
{
	if (count == 0)
	{
		return;
	}
	const int threads = parallel_worker_count(count, min_per_thread);
	if (threads <= 1)
	{
		fn(static_cast<std::size_t>(0), count);
		return;
	}

	const std::size_t chunk = (count + static_cast<std::size_t>(threads) - 1) / static_cast<std::size_t>(threads);
	std::vector<std::thread> workers;
	workers.reserve(static_cast<std::size_t>(threads - 1));

	for (int t = 1; t < threads; ++t)
	{
		const std::size_t begin = static_cast<std::size_t>(t) * chunk;
		if (begin >= count)
		{
			break;
		}
		const std::size_t end = std::min(count, begin + chunk);
		workers.emplace_back([begin, end, &fn]() {
			fn(begin, end);
		});
	}

	fn(static_cast<std::size_t>(0), std::min(count, chunk));

	for (auto& w : workers)
	{
		if (w.joinable())
		{
			w.join();
		}
	}
}

// Dynamic-chunk parallel_for over [0, count) where each worker initializes stack scratch once
// and pulls [begin, end) slices from `next_chunk()` until begin == end.
template <typename WorkerFn>
inline void parallel_for_dynamic(std::size_t count, std::size_t chunk_size, WorkerFn&& worker_fn)
{
	if (count == 0)
	{
		return;
	}
	const std::size_t safe_chunk = std::max<std::size_t>(1, chunk_size);
	const int threads = parallel_worker_count(count, safe_chunk);
	if (threads <= 1)
	{
		bool done = false;
		auto single_chunk = [&]() -> std::pair<std::size_t, std::size_t> {
			if (done)
			{
				return { 0, 0 };
			}
			done = true;
			return { 0, count };
		};
		worker_fn(single_chunk);
		return;
	}

	std::atomic<std::size_t> cursor{ 0 };
	auto next_chunk = [&]() -> std::pair<std::size_t, std::size_t> {
		const std::size_t begin = cursor.fetch_add(safe_chunk, std::memory_order_relaxed);
		if (begin >= count)
		{
			return { 0, 0 };
		}
		return { begin, std::min(count, begin + safe_chunk) };
	};

	std::vector<std::thread> workers;
	workers.reserve(static_cast<std::size_t>(threads - 1));
	for (int t = 1; t < threads; ++t)
	{
		workers.emplace_back([&]() {
			worker_fn(next_chunk);
		});
	}

	worker_fn(next_chunk);

	for (auto& w : workers)
	{
		if (w.joinable())
		{
			w.join();
		}
	}
}
} // namespace capitalist
