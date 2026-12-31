<!--
SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>

SPDX-License-Identifier: MPL-2.0
-->

# Power Flow Algorithm Details

This page provides detailed mathematical descriptions of the power flow algorithms implemented in power-grid-model.
For a summary and guidance on choosing the right algorithm, see
[Calculations](../user_manual/calculations.md#power-flow-algorithms).

## Nodal Equations

The nodal equations of a power system network can be written as:

$$
I_N = Y_{bus}U_N
$$

Where $I_N$ is the $N$ vector of source currents injected into each bus and $U_N$ is the $N$ vector of bus voltages.
The complex power delivered to bus $k$ is:

$$
S_{k} = P_k + jQ_k = U_{k} I_{k}^{*}
$$

Power flow equations are based on solving the nodal equations above to obtain the voltage magnitude and voltage angle at
each node and then obtaining the real and reactive power flow through the branches.
The following bus types can be present in the system:

- Slack bus: the reference bus with known voltage and angle; in power-grid-model referred to as the
  [source](../user_manual/components.md#source).
  See also [selection of slack bus](../advanced_documentation/terminology.md#slack-bus-pgm-internal).
- Load bus: a bus with known $P$ and $Q$.
- Voltage-controlled bus: a bus with known active power $P$ and voltage magnitude $U$. In power-grid-model this is
  modeled by an active [voltage_regulator](../user_manual/components.md#voltage-regulator) on a regulated load or
  generator and is supported by the Newton-Raphson power-flow method.

```{note}
Asymmetric power flow calculations require the network to have a reference to ground. For details and internal solution of asymmetric floating grids calculations in power-grid-model, please refer to [Floating grid handling](../user_manual/calculations.md#floating-grid-handling).
```

## Newton-Raphson power flow

Algorithm call: {py:class}`CalculationMethod.newton_raphson <power_grid_model.enum.CalculationMethod.newton_raphson>`

This is the traditional method for power flow calculations.
This method uses a Taylor series, ignoring the higher order terms, to solve the nonlinear set of equations iteratively:

$$
f(x) =  y
$$

Where:

$$
\begin{aligned}
    x    =  \begin{bmatrix}
            \delta \\
            U
            \end{bmatrix} =
            \begin{bmatrix}
            \delta_2 \\
            \vdots \\
            \delta_N \\
            U_2 \\
            \vdots \\
            U_N
            \end{bmatrix}
    \quad\text{and}\quad
    y    =  \begin{bmatrix}
            P \\
            Q
            \end{bmatrix} =
            \begin{bmatrix}
            P_2 \\
            \vdots \\
            P_N \\
            Q_2 \\
            \vdots \\
            Q_N
            \end{bmatrix}
    \quad\text{and}\quad
    f(x) =  \begin{bmatrix}
            P(x) \\
            Q(x)
            \end{bmatrix} =
            \begin{bmatrix}
            P_{2}(x) \\
            \vdots \\
            P_{N}(x) \\
            Q_{2}(x) \\
            \vdots \\
            Q_{N}(x)
            \end{bmatrix}
\end{aligned}
$$

As can be seen in the equations above $\delta_1$ and $V_1$ are omitted, because they are known for the
[slack bus](../advanced_documentation/terminology.md#slack-bus-pgm-internal).
In each iteration $i$ the following equation is solved:

$$
J(i) \Delta x(i) =  \Delta y(i)
$$

Where

$$
\begin{aligned}
    \Delta x(i)    & =  x(i+1) - x(i)
    \quad\text{and}\quad
    \Delta y(i)    & =  y - f(x(i))
\end{aligned}
$$

$J$ is the [Jacobian](https://en.wikipedia.org/wiki/Jacobian_matrix_and_determinant), a matrix with all partial
derivatives of
$\dfrac{\partial P}{\partial \delta}$, $\dfrac{\partial P}{\partial U}$, $\dfrac{\partial Q}{\partial \delta}$
and $\dfrac{\partial Q}{\partial U}$.

For each iteration the following steps are executed:

- Compute $\Delta y(i)$
- Compute the Jacobian $J(i)$
- Using LU decomposition, solve $J(i) \Delta x(i)  =  \Delta y(i)$ for $\Delta x(i)$
- Compute $x(i+1)$ from $\Delta x(i) =  x(i+1) - x(i)$

### Initialization

The start $x(0)$ is set by the `calculation_initialization` option
({py:class}`CalculationInitialization <power_grid_model.enum.CalculationInitialization>`):

- `default`: the default initialization, which is `linear` for Newton-Raphson.
- `linear`: a linear voltage guess.
  Every load and generator is replaced by the constant admittance $-\overline{S}$ at 1 p.u. (the specified reactive
  power of a regulated generator is left out), and the resulting linear network is solved once.
- `flat`: every node at 1 p.u. with the reference angle of the sources (`u_ref_angle`, the angle of their average
  voltage if there are several) plus its topological phase shift, a node with a source at the source's reference
  voltage.
- `average_source`: every node at the average reference voltage of all sources, with its topological phase shift.
  This is the start of the [iterative current](#iterative-current-power-flow) power flow.

In all cases, voltage regulated nodes then start at their reference magnitude `u_ref`, keeping the angle of the
start.

### User-provided initial voltage

The node input attributes `u_pu` and `u_angle` can supply an initial voltage phasor for iterative power-flow
calculations. Specify both attributes together; the magnitude must be greater than zero and the angle is in radians.
They are optional and can also be updated per batch scenario (experimental; requires
`experimental_features=ExperimentalFeatures.enabled`).

```python
# Assuming `node` is your node input array and `input_data` contains the rest of the grid:
node[AttributeType.u_pu] = [1.06, 1.045, 1.01]
node[AttributeType.u_angle] = [0.0, -0.08696, -0.22209]
input_data[ComponentType.node] = node
model = PowerGridModel(input_data)
result = model.calculate_power_flow()
```

For nodes without a supplied initial voltage, the configured initialization is used. When every bus has an initial
voltage, the configured initialization is skipped. If closed links merge multiple nodes into one bus, the supplied
phasors are averaged for that bus. In Newton-Raphson calculations, voltage-regulated buses still start at their
reference magnitude `u_ref`, as required by the voltage constraint.

The linear guess is a good start where load and generation are close to the source.
In a meshed transmission grid with much of the generation far from the source, it replaces that generation by
negative conductances, and the guess can lie outside the region where Newton-Raphson converges.
The calculation then diverges, or stops at a singular Jacobian, although the power flow has a solution that a flat
start reaches.
A flat start is also the common start of other power flow tools, which makes results and iteration counts comparable.

### Warm start in batch calculations

For time-series batches, `batch_initialization=BatchInitialization.previous_scenario` seeds each scenario from the
previous successful scenario's converged node voltages. This can reduce iterations when consecutive scenarios are
similar. The first scenario of a batch, the first scenario in each parallel chunk, and any scenario following a
failed scenario use the configured `calculation_initialization` and available node `u_pu`/`u_angle` values.

Precedence per bus is previous converged voltage, then node input/update, then `calculation_initialization`.
The warm state is remapped by node across topology changes; buses without a previous value fall back to the remaining
sources. In multi-threaded batches, scenarios are assigned to contiguous chunks, so each chunk starts cold and results
may differ slightly from sequential execution within the configured error tolerance. Linear methods do not use
initial voltages. This option is experimental and requires `experimental_features=ExperimentalFeatures.enabled`.

### PV nodes and reactive-power limits

In Newton-Raphson power flow, an active `voltage_regulator` replaces the reactive-power equation of the regulated node
by a voltage-magnitude constraint. The solver therefore treats the node as a PV node.

If the reactive power required to keep the voltage at `u_ref` exceeds the configured `q_min` or `q_max`, the regulated
object is clamped to the violated limit and the node is switched to PQ. The violated limit direction is reported in
`voltage_regulator.limit_violated`.

## Iterative current power flow

Algorithm call:
{py:class}`CalculationMethod.iterative_current <power_grid_model.enum.CalculationMethod.iterative_current>`

This algorithm is a Jacobi-like method for powerflow analysis.
It has a linear convergence rate as opposed to the quadratic convergence rate in the
[Newton-Raphson](#newton-raphson-power-flow) method.
This means that more iterations is needed to achieve similar convergence.
Additionally, [Newton-Raphson](#newton-raphson-power-flow) will be more robust converging in case of greater meshed
configurations.
Nevertheless, the iterative current algorithm will be faster most of the time.

The algorithm is as follows:

1. Build $Y_{bus}$ matrix
2. Initialization of $U_N^0$ to $1$ plus the intrinsic phase shift of transformers, unless node initial voltages are
   supplied as described above.
3. Calculate injected currents: $I_N^i$ for $i^{th}$ iteration.
   The injected currents are calculated as per ZIP model of loads and generation using $U_N$:
   $I_N = \overline{S_{Z}} \cdot U_{N} + \overline{(\frac{S_{I}}{U_{N}})} \cdot |U_{N}| +\overline{(\frac{S_{P}}{U_N})}$
4. Solve linear equation: $YU_N^i = I_N^i$
5. Check convergence: If maximum voltage deviation from the previous iteration is greater than the tolerance setting
   (i.e., $u^{(i-1)}_\sigma > u_\epsilon$), then go back to step 3.

The iterative current algorithm only needs to calculate injected currents before solving linear equations.
This is more straightforward than calculating the Jacobian, which was done in the Newton-Raphson algorithm.

Factorizing the matrix of linear equation is the most computationally heavy task.
The $Y_{bus}$ matrix here does not change across iterations which means it only needs to be factorized once to solve the
linear equations in all iterations.
The $Y_{bus}$ matrix also remains unchanged in certain batch calculations like timeseries calculations.

## Linear power flow

Algorithm call: {py:class}`CalculationMethod.linear <power_grid_model.enum.CalculationMethod.linear>`

This is an approximation method where we assume that all loads and generations are of constant impedance type regardless
of their actual {py:class}`LoadGenType <power_grid_model.enum.LoadGenType>`.
By doing so, we obtain huge performance benefits as the computation required is equivalent to a single iteration of the
iterative methods.
It will be more accurate when most of the load/generation types are of constant impedance or the actual node voltages
are close to 1 p.u.
When all the load/generation types are of constant impedance, the [Linear](#linear-power-flow) method will be the
fastest without loss of accuracy.
Therefore power-grid-model will use this method regardless of the input provided by the user in this case.

The algorithm is as follows:

1. Assume injected currents by loads $I_N=0$ since we model loads/generation as impedance.
   Admittance of each load/generation is calculated from rated power as $y=-\overline{S}$
2. Build $Y{bus}$.
   Add the admittances of loads/generation to the diagonal elements.
3. Solve linear equation: $YU_N = I_N$ for $U_N$

## Linear current power flow

Algorithm call: {py:class}`CalculationMethod.linear_current <power_grid_model.enum.CalculationMethod.linear_current>`

**This algorithm is essentially a single iteration of [iterative current power flow](#iterative-current-power-flow).**

This approximation method will give better results when most of the load/generation types resemble constant current.
Similar to [iterative current](#iterative-current-power-flow), batch calculations like timeseries will also be faster.
Same reason applies here: the $Y_{bus}$ matrix does not change across batches and as a result the same factorization
ould be used.

In practical grids most loads and generations correspond to the constant power type.
Linear current would give a better approximation than [Linear](#linear-power-flow) in such case.
This is because we approximate the load as current instead of impedance.
There is a correlation in voltage error of approximation with respect to the actual voltage for all approximations.
They are most accurate when the actual voltages are close to 1 p.u. and the error increases as we deviate from this
level.
When we approximate the load as impedance at 1 p.u., the voltage error has quadratic relation to the actual voltage.
When it is approximated as a current at 1 p.u., the voltage error is only linearly dependent in comparison.

## Retrieving calculation state

`PowerGridModel.calculate_power_flow` can return solver state together with the usual result data. Set
`get_model_state=True` to request the Y-bus, Jacobians, and nodal states:

```python
output_data, model_state = model.calculate_power_flow(get_model_state=True)

group = model_state.groups[0]
y_bus = group.y_bus
jacobians = group.jacobians
nodal_states = group.nodal_states
```

State is organized by solver group. The group mapping relates input node IDs to the solver's internal bus order. The
Y-bus is stored in CSR form; its row pointers and column indices define the positions of its admittance values.
`jacobian_structure` similarly provides the shared sparse pattern for the Jacobian blocks. Jacobians and nodal states
are sequences indexed by iteration; nodal voltage arrays are bus-major, with three phase values per bus for asymmetric
calculations.

To request only selected state, pass a `StateOutputRequest` for each scenario instead of `True`:

```python
from power_grid_model import StateOutputRequest

output_data, model_state = model.calculate_power_flow(get_model_state=[StateOutputRequest(nodal_state=True)])
```

The request flags select which data to capture, but not every method produces every kind of state. Newton-Raphson
provides Jacobians and nodal states per iteration. Iterative Current provides nodal states but no Jacobians. The linear
method has no iteration history, so Jacobians and nodal states are empty even when requested. For batch calculations,
`model_state` contains one state (or `None` for a failed scenario) per flattened scenario, and the request sequence
must have the same length.
