#include "Random.h"

#include <cmath>
#include <limits>

#include <algorithm>

static std::mt19937& generator()
{
	static std::mt19937 gen(std::random_device{}());
	return gen;
}

void rng::set_seed(unsigned int seed)
{
	generator().seed(seed);
}

bool rng::Chance(double probability)
{
	return Luck() < probability;
}

double rng::Luck()
{
	return std::generate_canonical<double, std::numeric_limits<double>::digits>(generator());
}

std::vector<unsigned int> rng::Discrete_distribution(std::vector<double>& weights, unsigned int runs)
{
	std::vector<unsigned int> results = {};
	std::discrete_distribution<int> dist(std::begin(weights), std::end(weights));

	for (unsigned int i = 0; i < runs; i++)
	{
		results.push_back(dist(generator()));
	}

	return results;
}

int rng::Discrete_distribution(std::vector<double> weights)
{
	std::discrete_distribution<int> dist(std::begin(weights), std::end(weights));
	return dist(generator());
}

unsigned int rng::Random_number(int min, int max, std::vector<int> used)
{
	std::uniform_int_distribution<int> dist(min, max - 1);

	int number = dist(generator());
	for (int tries = 0; tries < 1000 && std::find(used.begin(), used.end(), number) != used.end(); tries++)
	{
		number = dist(generator());
	}
	return number;
}

double rng::Around(double middle, double spread)
{
	if (spread <= 0) return middle;
	std::lognormal_distribution<double> dist(std::log(std::max(1e-9, middle)), spread);
	return dist(generator());
}
double rng::Long_tailed(double shape, double mean)
{
	if (shape <= 0) return mean;
	std::gamma_distribution<double> dist(shape, mean / shape);
	return dist(generator());
}
unsigned int rng::Normal_distribution(unsigned int mean, unsigned int standard_dev)
{
	if (standard_dev == 0)
	{
		return mean;
	}
	std::normal_distribution<double> dist(mean, standard_dev);
	return (unsigned int)std::max(0.0, dist(generator()));
}
