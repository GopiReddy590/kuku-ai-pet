// Checks the pet's need for fun.  c++ -std=c++17 pet_test.cc && ./a.out
#include "../pet.h"

#include <cassert>
#include <cstdio>

int main() {
    kuku::Pet pet;
    assert(pet.fun() == 80 && pet.mood() == kuku::Pet::Mood::kHappy);
    pet.Update(1000);
    assert(!pet.Update(1000 + 100 * 1000) && pet.fun() == 80);  // not yet a whole point
    assert(pet.Update(1000 + 130 * 1000) && pet.fun() == 79);
    // Hours later the pet is bored and sad.
    pet.Update(1000 + 6 * 3600 * 1000LL);
    assert(pet.fun() == 0 && pet.mood() == kuku::Pet::Mood::kSad);
    pet.Play();
    assert(pet.fun() == 30 && pet.mood() == kuku::Pet::Mood::kHappy);
    pet.Pat();
    assert(pet.fun() == 38);
    for (int i = 0; i < 10; ++i) pet.Play();
    assert(pet.fun() == 100);  // never above 100
    kuku::Pet low;
    low.Load("20");
    assert(low.fun() == 20 && low.mood() == kuku::Pet::Mood::kBored);
    low.Load("90,15");  // the older "food,fun" form
    assert(low.fun() == 15);
    low.Load("junk");
    assert(low.fun() == 15);
    kuku::Pet other;
    other.Load(pet.Save());
    assert(other.fun() == 100);
    std::puts("pet checks passed");
}
