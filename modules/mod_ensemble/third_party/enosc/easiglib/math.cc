#include "math.hh"

Math::Math(void *(*alloc)(size_t)) {
  exp2_table = static_cast<uint32_t *>(alloc(exp2_size * sizeof(uint32_t)));
  if (!exp2_table) return;

  float x=1.0f;
  for (int i=0; i<exp2_size; i++) {
    exp2_table[i] = static_cast<uint32_t>(x * (1<<23));
    x *= exp2_increment;
  }
}

uint32_t *Math::exp2_table;
