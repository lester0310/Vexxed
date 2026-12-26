// Tests of the formulas in particle files.
#include "particles/formula.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Is(const char* text, float expected, const Formula::Variables& variables = {}) {
  const auto formula = Formula::Parse(text);
  const float value = formula ? formula->Calculate(variables, [] { return 0.25f; }) : NAN;
  if (!(std::abs(value - expected) <= 0.0005f)) {
    std::printf("%s: %f and not %f\n", text, value, expected);
    ++failures;
  }
}

int main() {
  // Order of the operators
  Is("1", 1);
  Is(" 0.5 ", 0.5f);
  Is(".5+1", 1.5f);
  Is("1+2*3", 7);
  Is("(1+2)*3", 9);
  Is("8-3-2", 3);
  Is("8/4/2", 1);
  Is("2*3^2", 18);
  Is("-2+5", 3);
  Is("--2", 2);
  Is("3>2&1<0", 0);
  Is("3>2|1<0", 1);
  Is("2+1==3", 1);
  Is("2!=2", 0);
  Is("2<=2", 1);
  Is("1>=2", 0);
  Is("!0+1", 2);
  // Divisions that cannot be done give 0.
  Is("5/0", 0);
  Is("7%4", 3);
  Is("7.9%4", 3);
  Is("7.5\\4", 3.5f);
  Is("7%0", 0);
  // Functions
  Is("sin(90)", 1);
  Is("SIN 90*2", 2);
  Is("cos(180)", -1);
  Is("asin(1)", 90);
  Is("asin(2)", 0);
  Is("sqrt(9)", 3);
  Is("sqrt(-9)", 0);
  Is("sqr(3)", 9);
  Is("log(100)", 2);
  Is("ln(e)", 1);
  Is("ln(0)", 0);
  Is("abs(-3)", 3);
  Is("round(2.5)", 3);
  Is("rad(5)", 5);
  Is("ceil(2.5)", 2);  // swapped in the original too
  Is("floor(2.5)", 3);
  Is("0^(-1)", 0); // never endless
  // Variables
  const Formula::Variables variables{1.5f, 2, 6, 3, 0.75f, 5};
  Is("t", 1.5f, variables);
  Is("tsec", 2, variables);
  Is("tmax", 6, variables);
  Is("tr", 0.25f, variables);
  Is("ttd", 4.5f, variables);
  Is("ei", 3, variables);
  Is("eir*2", 1.5f, variables);
  Is("n", 5, variables);
  Is("rand", 0.25f);
  Is("t/tmax", 0, {});
  // Not a formula
  for (const char* text : {"", "1+", "(1", "1)", "foo", "sin", "1 2", "+", "1=2", "tt"})
    CHECK(!Formula::Parse(text));
  CHECK(!Formula::Parse(std::string(100000, '(')));
  CHECK(!Formula::Parse(std::string(100000, '-')));
  std::string deep = "1"; // more values that wait than there is room for
  for (int i = 0; i < 40; ++i)
    deep = "1+(" + deep + ")";
  CHECK(!Formula::Parse(deep));
  return failures == 0 ? 0 : 1;
}
