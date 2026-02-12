#include <iostream>
#include <mutex>
#include <shared_mutex>
#include <memory>
#include <algorithm>
#include <vector>

class Node : public std::enable_shared_from_this<Node> {
public:
	explicit Node(int value) : value_(value) {}
	
	Node(int value, std::shared_ptr<Node>& out, std::weak_ptr<Node>& in) : value_(value), out_(out), in_(in) {}
	int GetValue() {
		std::unique_lock l(m_);
		return value_;
	}
	void StoreValue(int value) {
		std::unique_lock l(m_);
		value_ = value;
	}
	void SetNeighbors(const std::shared_ptr<Node>& in, const std::shared_ptr<Node>& out) {
		std::unique_lock l(m_);
		out_ = out;
		in_ = in;
	}
private:
	int value_;
	std::shared_ptr<Node> out_;
	std::weak_ptr<Node> in_;
	std::mutex m_;
friend class Graph;
};

class Graph {
public:
	static void Swap(Node& a, Node& b) {
		if (&a == &b) {
			return;
		}
		// order does not matter with scoped_lock
		std::scoped_lock lock(a.m_, b.m_);
		std::swap(a.value_, b.value_);
	}

	static bool Delete(std::shared_ptr<Node> node) {
		if (!node) return false;
		while (true) {
			// Need to lock all nodes concurrently. Needs read on ptr first and optimistically joint lock
			std::shared_ptr<Node> in_snapshot;		
			std::shared_ptr<Node> out_snapshot;
			{
				std::unique_lock a_lock(node->m_);
				in_snapshot = node->in_.lock();
				out_snapshot = node->out_;
			}
			
			std::vector<std::unique_lock<std::mutex>> locks;
			locks.reserve(3);
			if (in_snapshot.get() != nullptr) {
				locks.emplace_back(in_snapshot->m_, std::defer_lock);
			}
			if (out_snapshot != nullptr && out_snapshot != in_snapshot) {
				locks.emplace_back(out_snapshot->m_, std::defer_lock);
			}
			if (node != out_snapshot && node != in_snapshot) {
				locks.emplace_back(node->m_, std::defer_lock);
			}
				
			// std::lock locks by memory address order, no risk of deadlock
			if (locks.size() == 1) {
				locks[0].lock();
			} else if (locks.size() == 2) {
				std::lock(locks[0], locks[1]);
			} else if (locks.size() == 3) {
				std::lock(locks[0], locks[1], locks[2]);
			}
			
			// verify snapshot is current
			if (out_snapshot != node->out_ || in_snapshot != node->in_.lock()) {
				continue;
			}
			// verify neighbors are still the same
			if ((out_snapshot && out_snapshot->in_.lock() != node) || (in_snapshot && in_snapshot->out_ != node)) {
				continue;
			}
				
			if (in_snapshot) {
				in_snapshot->out_ = out_snapshot;
			}
			if (out_snapshot) {
				out_snapshot->in_ = in_snapshot;
			}
			node->out_.reset();
			node->in_.reset();
			break;
		}
		return true;
	}
private:
	Graph() = delete;
};

// concurrent queue that uses reader writer lock
template <typename T>
class PriorityQueue {
public:	
	void Push(T x) {
		std::unique_lock<std::shared_mutex> lock(m_);
		data_.push_back(std::move(x));
		std::push_heap(data_.begin(), data_.end());
	}
		
	bool Pop(T& out) {
		std::unique_lock<std::shared_mutex> lock(m_);
		if (!data_.empty()) {
			std::pop_heap(data_.begin(), data_.end());
			out = std::move(data_.back());
			data_.pop_back();
			return true;
		}
		return false;
		
	}
		
	bool Top(T& out) const {
		std::shared_lock<std::shared_mutex> lock(m_);
		if (!data_.empty()) {
			out = data_.front();
			return true;
		}
		return false;
		
	}
		
	bool Empty() const {
		std::shared_lock<std::shared_mutex> lock(m_);
		return data_.empty();
		
	}
private:
	std::vector<T> data_;
	mutable std::shared_mutex m_;
};

int main(int argc, char *argv[]) {
	
	// Graph
	auto n = std::make_shared<Node>(3);
	auto prev = std::make_shared<Node>(4);
	auto nxt = std::make_shared<Node>(5);
	n->SetNeighbors(prev, nxt);
	prev->SetNeighbors(nullptr, n);
	nxt->SetNeighbors(n, nullptr);
	Graph::Delete(n);
	
	// Queue
	PriorityQueue<int> pq;
	pq.Push(3);
	pq.Push(4);
	int l;
	pq.Top(l);
	pq.Pop(l);
	
}