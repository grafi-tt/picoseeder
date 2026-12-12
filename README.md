# Picoseeder

Seeding random number generators (or any other algorithm relying on a seed value) properly is not that easy. Picoseeder is a header-only C++20 library, which provides simple and versatile functionality for secure seeding. You don't need to bother about:

* inserting a distinct separator between seeds to avoid unintended collision,
* manually encoding different types of seeds to the required format, and
* compromising with insecure or inflexible hashing procedure.

Its algorithm is based on well established ingredients: [MessagePack](https://msgpack.org/) and [BLAKE3](https://github.com/BLAKE3-team/BLAKE3). Picoseeder encodes given seeds by MessagePack, and feeds them to BLAKE3 cryptographic hash function. For additional safety, BLAKE3 is used in key derivation mode with the distinct context string "jp.grafi.picoseeder". Picoseeder is self-contained: it consists of compact implementation of these algorithms written from scratch.

Whereas I wrote picoseeder primarily for seeding, it's just a cryptographic hash function for structured data, which supports arbitrary output length. So you may use picoseeder just for hashing purpose.

## Usage

```cpp
picoseeder::Seeder s;
s << "foo" << "bar" << 42 << 3.14 << std::vector{-1, 2, -3};
// Or you can write as: picoseeder::Seeder s{"foo" << "bar" << 42 << 3.14 << std::vector{-1, 2, -3}};
std::array<uint32_t, 4> seeded_state = s.emit<std::array<uint32_t, 4>>();
uint64_t some_aux_state = s.emit<uint64_t>();
```

TODO: explain details.

## LICENSE

Picoseeder is dedicated to the public domain under [CC0 1.0 Universal](LICENSE).
