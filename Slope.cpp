#include "Slope.h"

Slope::Slope() = default;

Slope::Slope(int begin, int end, int numSteps) {
	float invStep = 1.0f / numSteps;
	current = begin;
	step = (end - begin) * invStep;
}

float Slope::get() const {
	return current;
}

void Slope::advance() {
	current += step;
}