#include <iostream>
#include <queue>
#include <mutex>
#include <optional>
#include <condition_variable>
#include <thread>
#include <future>
#include <chrono>

template <typename T>
class BlockingQueue {
public:
	BlockingQueue() = default;

	void Push(const T& x) {
		{
			std::unique_lock<std::mutex> l{m_};
			data_.push(x);
		}
		cv_.notify_one();
	}
		
	void Push(T&& x) {
		{
			std::unique_lock<std::mutex> l{m_};
			data_.push(std::move(x));
		}
		cv_.notify_one();	
	}
		
	std::optional<T> Pop() {
		std::unique_lock<std::mutex> l{m_};
		bool success = cv_.wait_for(
			l,
			std::chrono::seconds(1),
			[this]{ return !data_.empty(); });
		if (!success) return std::nullopt;
		auto x = std::move(data_.front());
		data_.pop();
		return std::optional<T>(x);
	}
		
	std::optional<T> Front() {
		std::lock_guard<std::mutex> l{m_};
		return data_.empty() ? std::nullopt : std::optional<T>{data_.front()};
	}
		
	std::optional<T> Back() {
		std::lock_guard<std::mutex> l{m_};
		return data_.empty() ? std::nullopt : std::optional<T>{data_.back()};
	}
		
	std::size_t Size() {
		std::lock_guard<std::mutex> l{m_};
		return data_.size();
	}
		
	bool Empty() {
		std::lock_guard<std::mutex> l{m_};
		return data_.empty();
	}
private:
	std::queue<T> data_;
	std::mutex m_;
	std::condition_variable cv_;
};

void prime_finder(int n) {
	std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
	std::promise<bool> p;
	std::future<bool> f = p.get_future();
	
	std::thread t {
		[p = std::move(p), n]() mutable {
			for (int i = 2; i <= n/2; i++) {
				if (n % i == 0) {
					p.set_value(false);
					return;
				}
			}
			p.set_value(true);
		}
	};
	
	
	std::cout << n << " is prime: " << f.get() << "\n";
	std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
	auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
	std::cout << "Time taken: " << duration.count() << "\n";
	
	t.join();
}

int main(int argc, char *argv[]) {
	BlockingQueue<int> queue;
	std::thread producer {
		[&queue] {
			for (int i=0; i<100; i++) {
				queue.Push(i);
			}
		}
	};
	std::thread consumer {
		[&queue] {
			std::cout << "Consumer: \n";
			for (int i=0; i<101; i++) {
				auto res = queue.Pop();
				if (res) {
					std::cout << *res;
				} else {
					std::cout << "NULL";
				}
			}
			std::cout << "\n";
		}
	};
	producer.join();
	consumer.join();
	
	prime_finder(5);
	prime_finder(20);
	
}