# Conventions

Everything in the platform follows the definitions below. They are the contract
between the engine, the solvers, the serialisation formats and the documentation.

## Faces and colours

Faces are indexed `U=0 R=1 F=2 D=3 L=4 B=5`, matching the facelet string order

```
U*9 R*9 F*9 D*9 L*9 B*9     (54 characters, e.g. "UUUUUUUUURRR...")
```

A facelet is `face * 9 + row * 3 + col`, rows top-to-bottom and columns
left-to-right **as seen from outside the face**. Consequently the U face's first
row borders B and the D face's first row borders F, which is the widely used
"URFDLB" layout.

## Moves

A move id is face-major: `id / 3` is the face, `id % 3 + 1` the number of
clockwise quarter turns as seen from outside. `U`, `U2`, `U'` are ids 0, 1, 2.
The inverse of `U` is `U'`, of `U2` it is `U2`.

Metrics: `HTM` counts every turn as 1, `QTM` counts half turns as 2, `STM` is
identical to HTM for face-turn-only algebra (slice moves are expanded into face
turns in this version).

## Corners and edges

Corner positions, in cubie order:

| id | position | notes |
|---|---|---|
| 0 | URF | U/D facelet first |
| 1 | UFL | |
| 2 | ULB | |
| 3 | UBR | |
| 4 | DFR | |
| 5 | DLF | |
| 6 | DBL | |
| 7 | DRB | |

Edge positions: `UR UF UL UB DR DF DL DB FR FL BL BR` (ids 0..11). The "primary"
face of an edge is U or D for the eight outer edges and F or B for the four
middle-slice edges (`FR FL BL BR`).

`cp[p]`/`ep[p]` give the cubie occupying position `p`; `co[p]`/`eo[p]` its
orientation in that position.

## Orientation

For a corner position the three facelets are ordered so that the U/D facelet
comes first and the triple of normals is *left-handed* (`det = -1`). The twist of
a cubie placed at that position is the index `k` of the facelet that carries the
cubie's U/D colour: facelet `k` hosts cubie colour `(k - o) mod 3`.

For an edge the first facelet is the primary one (U/D or F/B); the flip is 0 when
the cubie's primary colour sits on it, 1 otherwise.

These definitions are not typed in by hand: `core/src/geometry.cpp` derives them
from the 3D position of every sticker, and `algorithms/tests/test_bfs.cpp`
validates the result against the published position counts.

## Reachability

A cubie state is *reachable* exactly when

1. `cp` and `ep` are permutations,
2. `sum(co) = 0 (mod 3)`,
3. `sum(eo) = 0 (mod 2)`,
4. `parity(cp) = parity(ep)`.

`core::validate` reports `invalid`, `unreachable`, `reachable` or `solved`
according to those tests. The reachable state count is

```
8! * 3^7 * 12! * 2^11 / 2 = 43 252 003 274 489 856 000
```

## Random states

`core::random_state` draws `cp` uniformly from `S8`, seven twists uniformly from
`Z3`, `ep` uniformly from `S12` and eleven flips from `Z2`; the last twist and
flip are forced by the invariants, and if the parities disagree two edges are
swapped. That parity fix is an involution mapping the unreachable half of the
state space onto the reachable half, so the draw is uniform over legal positions
- not merely "a random walk that usually looks scrambled".

Random *move* scrambles (`core::random_move_scramble`) are a different
distribution: convenient for human-facing scramble strings, but they are not
uniform over positions, and the experiment records say which one was used.
