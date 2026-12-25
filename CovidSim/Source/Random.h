#pragma once

#include <vector>
#include <random>

//Every draw in the model comes from one generator, so a run can be repeated by giving it the same seed.
namespace rng
{
	void set_seed(unsigned int seed);

	bool Chance(double probability); //true this often

	std::vector<unsigned int> Discrete_distribution(std::vector<double>& weights, unsigned int runs);
	int Discrete_distribution(std::vector<double> weights);
	unsigned int Random_number(int min, int max, std::vector<int> used = {}); //max is not included
	unsigned int Normal_distribution(unsigned int mean, unsigned int standard_dev);
}
