#ifndef SLOPE_H
#define SLOPE_H

class Slope {
private:
	float current, step;

public:
	Slope();
	Slope(int begin, int end, int numSteps);

	float get() const;
	void advance();
};

#endif // !SLOPE_H
