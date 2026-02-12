#include <iostream>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <vector>
#include <optional>
#include <memory>
#include <chrono>
#include <random>

enum class OrderType {
	LATTE,
	ESPRESSO,
	CAPPUCINO
};

struct Order {
	OrderType type;
	int count;
	int customer_id;
};

template <typename T>
class Channel {
public:
	Channel(int max_size) : on_(true), max_size_(max_size) {};
	bool Add(const T& item) {
		std::unique_lock<std::mutex> l(m_);
		cv_full_.wait(l, [this]() { return data_.size() < max_size_ || !on_; });
		if (!on_) return false;
		data_.push_back(item);
		l.unlock();
		cv_.notify_one();
		return true;
	}
		
	bool Add(T&& item) {
		std::unique_lock<std::mutex> l(m_);
		cv_full_.wait(l, [this]() { return data_.size() < max_size_ || !on_; });
		if (!on_) return false;
		data_.push_back(std::move(item));
		l.unlock();
		cv_.notify_one();
		return true;
	}
	
	std::optional<T> Remove() {
		std::unique_lock<std::mutex> l(m_);
		cv_.wait(l, [this]() { return !data_.empty() || !on_; });
		if (!on_ && data_.empty()) return std::nullopt;
		auto item = std::move(data_.front());
		data_.pop_front();
		cv_full_.notify_one();
		return std::optional<T>(item);
	}
	
	void TurnOff() {
		{
			std::lock_guard<std::mutex> l(m_);
			on_ = false;
		}
		cv_.notify_all();
		cv_full_.notify_all();
	}
private:
	std::deque<T> data_;
	std::mutex m_;
	std::condition_variable cv_;
	std::condition_variable cv_full_;
	bool on_;
	int max_size_;
};

class Customer {
public:
	Customer(
		std::shared_ptr<Channel<Order>> orders,
		std::shared_ptr<Channel<Order>> ready,
		int id
	) : orders_(orders), ready_(ready), id_(id) {}
	
	void Start() {
		while (true) {
			auto order = ready_->Remove();
			if (!order) return;
			if (order->customer_id == id_) {
				std::cout << "Order " << static_cast<int>(order->type) << " for customer " << order->customer_id << " delivered!\n";
			} else {
				ready_->Add(std::move(*order));
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
			}
		}
	}
	int Id() const { return id_; }
private:
	std::shared_ptr<Channel<Order>> orders_;
	std::shared_ptr<Channel<Order>> ready_;
	int id_;
};

class OrderTaker {
public:
	OrderTaker(
		std::shared_ptr<Channel<Order>> orders,
		std::shared_ptr<Channel<Order>> ready,
		std::shared_ptr<std::vector<Customer>> customers
	) : orders_(orders), ready_(ready), customers_(customers) {}
	
	void Start() {
		unsigned seed = std::chrono::system_clock::now().time_since_epoch().count();
		std::mt19937 generator(seed);
		std::uniform_int_distribution<std::size_t> distribution(0, customers_->size() - 1);			
		std::uniform_int_distribution<std::size_t> distribution_order_type(0, 2);
		while (true) {
			std::size_t randomIndex = distribution(generator);
			auto id = (*customers_)[randomIndex].Id();
			
			auto order_type = static_cast<OrderType>(distribution_order_type(generator));
			
			Order order{order_type, 1, id};
			std::cout << "Took order type " << static_cast<int>(order.type) << " for customer " << order.customer_id << "\n";
			auto success = orders_->Add(std::move(order));
			if (!success) return;
			std::this_thread::sleep_for(std::chrono::seconds(1));
		}
	}
private:
	
	std::shared_ptr<Channel<Order>> orders_;
	std::shared_ptr<Channel<Order>> ready_;
	std::shared_ptr<std::vector<Customer>> customers_;
};

class Barista {
public:
	Barista(
		std::shared_ptr<Channel<Order>> orders,
		std::shared_ptr<Channel<Order>> ready
	) : orders_(orders), ready_(ready) {}
	
	void Start() {
		while (true) {
			auto order = orders_->Remove();
			if (!order) return;
			std::cout << "Start preparing order type " << static_cast<int>(order->type) << " for customer " << order->customer_id << "\n";
			std::this_thread::sleep_for(std::chrono::milliseconds(500));
			ready_->Add(std::move(*order));
			std::cout << "Finish preparing order type " << static_cast<int>(order->type) << " for customer " << order->customer_id << "\n";
		}
	}
private:
	
	std::shared_ptr<Channel<Order>> orders_;
	std::shared_ptr<Channel<Order>> ready_;
};

int main(int argc, char *argv[]) {
	// Only one process owns the data at any given time
	
	auto orders_channel = std::make_shared<Channel<Order>>(5);
	auto ready_channel = std::make_shared<Channel<Order>>(5);
	auto customers = std::make_shared<std::vector<Customer>>();
	customers->reserve(8);
	for (int i = 0; i < 8; i++) {
		Customer c(orders_channel, ready_channel, i);
		customers->push_back(std::move(c));
	}
	OrderTaker order_taker(orders_channel, ready_channel, customers);
	Barista barista1(orders_channel, ready_channel);	
	Barista barista2(orders_channel, ready_channel);

	std::vector<std::thread> customer_threads;
	for (int i = 0; i < 8; i++) {
		customer_threads.emplace_back(&Customer::Start, &(*customers)[i]);
	}
	
	std::thread barista1_t(&Barista::Start, &barista1);
	std::thread barista2_t(&Barista::Start, &barista2);
	std::thread order_taker_t(&OrderTaker::Start, &order_taker);
	
	std::this_thread::sleep_for(std::chrono::seconds(15));

	std::cout << "Closing shop\n";	
	orders_channel->TurnOff();
	order_taker_t.join();
	
	barista1_t.join();
	barista2_t.join();
	
	ready_channel->TurnOff();
	for (int i = 0; i < 8; i++) {
		customer_threads[i].join();
	}
	std::cout << "Done\n";
	return 0;
}