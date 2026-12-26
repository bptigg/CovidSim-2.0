#pragma once

#include <utility>
#include <vector>
#include <random>

//Every draw in the model comes from one generator, so a run can be repeated by giving it the same seed. The one
//exception is what a government draws for itself, which has a stream of its own, seeded from the same number.
namespace rng
{
	void set_seed(unsigned int seed);

	bool Chance(double probability); //true this often
	//The number that Chance draws, from 0 up to but not including 1, for when what it is to be compared with takes a long
	//time to work out. Luck() < probability is the same as Chance(probability).
	double Luck();

	std::vector<unsigned int> Discrete_distribution(std::vector<double>& weights, unsigned int runs);
	int Discrete_distribution(std::vector<double> weights);
	//max is not included. When nearly every number between min and max is in used, this may give one of them back
	//rather than searching for ever, so callers must not depend on the answer being new.
	unsigned int Random_number(int min, int max, std::vector<int> used = {});
	unsigned int Normal_distribution(unsigned int mean, unsigned int standard_dev);
	//A long-tailed draw with the given average. A low shape makes most draws small and a few of them very large,
	//which is how infectiousness varies between people: most pass it to nobody and a few to a great many.
	double Long_tailed(double shape, double mean);
	//A draw whose logarithm is normal: half the draws fall below the middle value, a few run far above it. This is
	//the shape of how long people stay somewhere, and of a good many other everyday durations.
	double Around(double middle, double spread);

	//Luck of its own, for something whose draws must not change anybody else's. It repeats with the same seed too.
	class stream
	{
		std::mt19937 m_generator;
	public:
		explicit stream(unsigned int seed) : m_generator(seed) {}
		bool Chance(double probability) { return std::bernoulli_distribution(probability)(m_generator); }
	};

	//Puts the items in a random order.
	template<typename T> void shuffle(std::vector<T>& items)
	{
		for (size_t i = items.size(); i > 1; i--)
		{
			std::swap(items[i - 1], items[Random_number(0, (int)i)]);
		}
	}
}
