/* The calculator's <math.h> (OpenLibm) has no M_PI, M_E ... unless __BSD_VISIBLE is set:
   a PC's has them. Taken away here so that code using them fails in the simulator too.
   In an add-in: #define PI 3.14159265358979323846 */
#include_next <math.h>
#if !__BSD_VISIBLE
#undef M_E
#undef M_LOG2E
#undef M_LOG10E
#undef M_LN2
#undef M_LN10
#undef M_PI
#undef M_PI_2
#undef M_PI_4
#undef M_1_PI
#undef M_2_PI
#undef M_2_SQRTPI
#undef M_SQRT2
#undef M_SQRT1_2
#undef MAXFLOAT
#undef HUGE
#endif
