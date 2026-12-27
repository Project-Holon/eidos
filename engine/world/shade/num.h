/* engine/world/shade/num.h -- the maths library's functions as the shading uses them: the same result everywhere. */
#ifndef EIDOS_SHADE_NUM_H
#define EIDOS_SHADE_NUM_H

double shade_sin(double x);
double shade_cos(double x);
double shade_atan2(double y, double x);
double shade_exp(double x);
double shade_pow(double x, double y);
double shade_hypot(double x, double y);

#endif
