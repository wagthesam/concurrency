#include <iostream>
#include <random>
#include <array>
#include <functional>
#include <thread>

static const int PARTITIONS = 9;
static const int N = 10000;

void acc(std::array<int, N> &arr, int start, int end, std::array<int, PARTITIONS>& res, int idx) {
	std::cout << "Thread (" << std::this_thread::get_id() << ") work from: " << start << " to " << end << "\n";
	int sum = 0;
	for (int i = start; i < end; i++) {
		sum += arr[i];
	}
	res[idx] = sum;
}

using namespace std;
int main(int argc, char *argv[]) {
	std::random_device rd;
	std::mt19937 gen(rd());
	int min = 1;
	int max = 100000;
	std::uniform_int_distribution<> distrib(min, max);
	
	std::array<int, N> arr;
	for (int i=0; i<N; i++) {
		arr[i] = distrib(gen);
	}
	
	int chunk_size = N/PARTITIONS;
	
	std::array<std::thread, PARTITIONS> threads;	
	std::array<int, PARTITIONS> res;
	for (int i = 0; i < PARTITIONS; i++) {
		int upper = i == PARTITIONS - 1 ? N : (i+1)*chunk_size;
		threads[i] = std::thread(acc, std::ref(arr), i*chunk_size, upper, std::ref(res), i);
	}
	
	for (int i = 0; i < PARTITIONS; i++) {
		threads[i].join();
	}
	
	int sum = 0;
	for (int i = 0; i < PARTITIONS; i++) {
		sum += res[i];
	}
	std::cout << "Result: " << sum << "\n";
}