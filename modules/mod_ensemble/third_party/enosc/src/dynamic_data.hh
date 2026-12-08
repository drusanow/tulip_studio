#pragma once

#include "dsp.hh"

static constexpr int sine_size = 512 + 1;
static constexpr int cheby_tables = 16;
static constexpr int cheby_size = 512 + 1;
static constexpr int fold_size = 1024 + 1;

// (Tulip Studio: the tables are allocated by the constructor, with alloc,
// so they can live in PSRAM; they were static arrays. Uses are (*X).)
struct DynamicData {
  using sine_t = Buffer<std::pair<s1_15, s1_15>, sine_size>;
  using cheby_t = Buffer<Buffer<f, cheby_size>, cheby_tables>;
  using fold_t = Buffer<std::pair<f, f>, fold_size>;
  using fold_max_t = Buffer<f, (fold_size-1)/2 + 1>;
  using triangles_t = Buffer<Buffer<f, 9>, 8>;
  DynamicData(void *(*alloc)(size_t));
  static sine_t *sine;
  static cheby_t *cheby;
  static fold_t *fold;
  static fold_max_t *fold_max;
  static triangles_t *triangles;
};
