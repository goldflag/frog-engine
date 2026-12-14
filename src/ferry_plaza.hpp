#pragma once
namespace frog::architecture {
struct Builder;

// Both are relative to the Ferry Building clock tower. +Z points inland
// along Market Street, with local ground at 3.3 m above mean sea level.
void ferryTerminal(Builder& b);
void ferryPlaza(Builder& b);
} // namespace frog::architecture
