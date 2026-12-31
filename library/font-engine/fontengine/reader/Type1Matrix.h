#ifndef FE_TYPE1_MATRIX_H
#define FE_TYPE1_MATRIX_H

#include "fontengine/reader/Type1FontInternal.h"

int fe_type1_matrix_metrics(FontEngineType1View *view, double matrix[6], const double *bbox);
int fe_type1_apply_matrix(FontEngineType1View *view, const double matrix[6]);

#endif
