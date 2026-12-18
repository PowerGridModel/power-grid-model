<!--
SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>

SPDX-License-Identifier: MPL-2.0
-->

# Design of the Power Grid Model core

The Power Grid Model at its core is a header-only C++ interface library, wrapped by a dynamic/shared C API library.
The core itself is an engine called the `MainModel` that provides the C++ interface and contains the logic for the various
aspects that play a role in power grid calculations.
The `MainModel` itself can be decomposed into an API part, a dispatch part, the grid model and the actual
[calculation logic](#calculation-logic-and-data-flow).

## Calculation logic and data flow

The logic involved in power grid calculations in turn can be divided in a number of separate modules.
Coincidentally, those phases also translate to fields of expertise, which enables a reasonably clean architecture.

| Logic/control module                               | Description                                                                                                       | Expertise              |
| -------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- | ---------------------- |
| I/O                                                | Constructing, updating, and outputting components in the power grid                                               | Software Engineering   |
| Electrical parameter construction                  | Constructing electrical parameters from the power grid components                                                 | Electrical Engineering |
| General topology construction                      | Constructing the overall topological layout of the grid, including open connections and disabled components       | Topology               |
| Topology reduction                                 | Splitting the general topological layout into a multi-scale topological representation by merging links on nodes  | Topology               |
| Mathematical topology construction                 | Constructing a graph representation of the reduced topology for efficient matrix solving                          | Topology               |
| $Y_{\text{bus}}$ construction                      | Constructing the $Y_{\text{bus}}$ from the electrical parameters and the mathematical topology                    | Electrical Engineering |
| Solver construction/Grid extraction                | Translation from $Y_{\text{bus}}$ to a solvable system of equations and from the solution back to physical values | Physics                |
| Math solving                                       | Abstract solution to the macro-scale system of equations                                                          | Mathematics            |
| Topological node solving                           | Abstract solution to the micro-scale structure using the macro-scale solution                                     | Mathematics            |

```{note}
Software Engineering obviously also plays a role in the general design, but that general design does not involve the
logic/control flow and therefore is not listed in this table.
```

The data flow can be visualized as such:

```{mermaid}
graph TD
    ComponentInput(Input/Update data) -->|Input| Components[Power Grid Components]

    Params[Electrical parameters]
    Components -->|Electrical parameter construction| Params
    Components -->|Static topology construction| GeneralTopo["General Topology (including disabled components)"]

    GeneralTopo -->|Topology reduction| ReducedTopo["Reduced Topology (split into topological nodes and substructures)"]

    ReducedTopo -->|Mathematical topology construction| MathTopo[Mathematical topology]

    MathTopo -->|Ybus construction| Ybus(Ybus)
    Params --> Ybus

    Ybus -->|Solver construction| Equations(Solvable system of equations)
    Equations -->|Math solving| Solution(Mathematical solution)

    Solution -->|Grid extraction| MacroGridResult(Macro-grid result)
    Ybus --> MacroGridResult

    MacroGridResult -->|Optional optimization| Params

    MacroGridResult -->|Topological node solving| FullGridResult("Full grid result")
    ReducedTopo --> FullGridResult

    FullGridResult -->|Component extraction| ComponentsOutput(Components result)
    Components --> ComponentsOutput

    ComponentsOutput -->|Output| Output(Output data)
```

## Detailed Power Grid Model core design

The sheer size and complexity of the Power Grid Model core implementation makes it hard to generate an up-to-date and
comprehensive graph of its design.
For a full overview of the core, it is recommended to build and access the Power Grid Model core documentation by
following the steps in the [build guide](./build-guide.md#documentation).

### Three-phase values and tensors

Symmetric calculations use scalar `double` and `std::complex<double>` values.
Asymmetric calculations use fixed-size three-element vectors and column-major 3x3 tensors;
neutral-line calculations also use a 4x4 tensor.
These types own zero-initialized `std::array` storage, with no dynamic allocation.
Diagonal tensors store only their three diagonal coefficients.

Arithmetic operators work coefficient-wise; use `dot` for matrix products.
Comma initialization lists coefficients row by row, independently of the column-major storage order.
A single complex vector value constructs a balanced phasor with phase rotations;
`piecewise_complex_value` repeats the value without rotation.
Operations return owning values, while writable solver-block views retain their parent's stride.
Assignments to views evaluate the right-hand side before writing, including overlapping views.

Constructors and tensor operations are `constexpr` where possible.
Constant evaluation of standard math functions still depends on the compiler and standard library;
there are no separate constexpr math approximations.
Tests share compile-time and runtime cases, probing constant-evaluation support for library-dependent math.
Runtime cases always run.

The same fixed-size array type holds the larger solver blocks (up to 12x12, e.g. the Newton-Raphson state estimation
gain blocks).
Block products in the sparse LU solver go through explicit fused kernels (`add_product`, `subtract_product`) instead of
temporaries; there are no lazy expression templates.
Dense LU factorization of the diagonal blocks (`DenseLUFactor`, full pivoting) works directly on these arrays, with a
fixed-size `Permutation` type.
The core has no linear algebra library dependency.
