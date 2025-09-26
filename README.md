# CS670 Assignment 1 — Secure Profile Updates with MPC
## Submission Details
| **Name**       | **Roll Number** | **Email**                  |
|----------------|-----------------|-----------------------------|
| Wattamwar Akanksha Balaji   | 221214         | akankshab22@iitk.ac.in     |

## Overview
This assignment implements **secure user-profile updates** in a recommendation system under the additive secret-sharing model.  

We represent users and items by latent vectors:
- $ U \in \mathbb{Z}^{m \times k} $ (user profiles)  
- $ V \in \mathbb{Z}^{n \times k} $ (item profiles)  

A prediction for the interaction of user $i$ and item $j$ is: 
$
\hat{r}_{ij} = \langle u_i, v_j \rangle
$

After each query, user profiles are updated as:
$
u_i \leftarrow u_i + v_j \cdot (1 - \langle u_i, v_j \rangle).
$

To preserve privacy, **U and V are secret-shared** between two parties (P0 and P1). The helper (P2) distributes blinds for MPC.

---


## Components

- **gen_queries.cpp :**  
  Generates public queries and secret shares of item indices (basis vectors). Outputs:
  - `queries.txt` (user indices $i$)  
  - `party0.jshares`, `party1.jshares` (secret shares of basis vectors of item indices $j$)  

- **p0 / p1 (from pB.cpp) :**  
  Parties P0 and P1 hold additive shares of $U$ and $V$.  
  They:
  1. Receive random seeds from P2 for matrix initialization.  
  2. Load their respective query shares.  
  3. For each query, perform secure oblivious read, secure dot product, compute $\delta = 1 - \langle u_i, v_j \rangle$, and securely update $u_i$.  

- **p2.cpp :**  
  Acts as the helper server.  
  Generates blinds for secure multiplication and distributes them to P0/P1.  
  Synchronizes queries across both parties.

---

## Secret Sharing Implementation

We use **additive secret sharing over a finite field $\mathbb{Z}_p$**, where $p$ is a large prime close to $2^{31}$ (specifically, $p = 2^{31}-1 = 2147483647$). All arithmetic (addition, subtraction, multiplication) is performed modulo $p$. This ensures no overflow and preserves group structure.

1. **Sharing a Value or Vectors**

    For any value $x \in \mathbb{Z}_p$:  
    1. Choose a random share $x_0 \in \mathbb{Z}_p$.  
    2. Set the other share as:
    $
    x_1 = (x - x_0) \bmod p
    $
    3. Give $x_0$ to Party P0 and $x_1$ to Party P1.  

    Now:
    $
    x = (x_0 + x_1) \bmod p.
    $

    The same principle extends to vectors. For any vector $v \in \mathbb{Z}_p^k$:  
    - Generate shares $v_0, v_1$ such that:
    $
    v = v_0 + v_1 \pmod p
    $


2. **Initialization of Matrix $U$ and $V$**
    - Matrices $U \in \mathbb{Z}_p^{m \times k}$ and $V \in \mathbb{Z}_p^{n \times k}$ are shared entry-wise.  
    - Each party $i$ randomly initializes $U_i$ and $V_i$. These matrices become the shares of $U$ and $V$ which means $U = U_0 + U_1$ and $V = V_0 + V_1$.


3. **Sharing Basis Vectors (for item index $j$)**

    For a query of user $i$, the `gen_queries.cpp` selects the column vector $v_j$ of $V$ and sends it to P0 and P1 without revealing $j$. This is done as follows:
    1. Encode $j$ as a one-hot basis vector $e_j \in \mathbb{Z}_p^n$. Example for $n=5, j=3$:
    $
    e_j = [0, 0, 0, 1, 0]
    $
    2. Generate random shares $e_j^0, e_j^1$ such that:
    $
    e_j = e_j^0 + e_j^1 \pmod p
    $
    3. Party P0 holds $e_j^0$, Party P1 holds $e_j^1$.  

    When both parties perform oblivious read on their $V$-shares with their $e_j$-shares, they obliviously obtain shares of $v_j$ without revealing $j$.

4. **Dot Product via Du - Attalah Protocol**

    To securely multiply two **shared vectors** $D = D_0 + D_1$ and $t = t_0 + t_1$, we use Du - Attalah Protocol.  

    - P2 generates a random triples for each party and send it to them:
        - P0 gets $X_0, Y_0, \alpha_0, \quad \text{where } \alpha_0 = X_{1} \cdot Y_0 + \alpha \pmod p$
        - P1 gets $X_1, Y_1, \alpha_1, \quad \text{where } \alpha_1 = X_{0} \cdot Y_1 - \alpha \pmod p $
    - Each party uses these blinds to get additive shares of $z = D \cdot t$.
---

## Secure Computation
1. **Obtaining $V[j]$ Shares**  
   Parties perform oblivious read on $V$ and basis vector of j to get the shares of $V[j]$.

2. **Secure Inner Product**  
   To compute $\langle u_i, v_j \rangle$,
   - Parties receive triples $(D, t, \alpha)$ from p2.
   - They locally compute masked vectors.  
   - Exchange masked values with each other.  
   - Follow the vectorised Du-Attalah protocol to get additive shares of the dot product.

3. **Delta Computation**  
   Each party computes $\delta = 1 - \langle u_i, v_j \rangle$ securely. Shares of 1 are distributed as P0 = 1 and P1 = 0. This does not reveal any information.

4. **Update**  
   For each coordinate $t$:  
   $
   u_i[t] \leftarrow u_i[t] + v_j[t] \cdot \delta
   $
   performed via secure multiplication using Du-Attalah protocol.

---

## Communication Rounds

The protocol involves **three parties**:  
- **P0** and **P1**: the computing parties, who hold additive shares of all values.  
- **P2**: a helper, who only generates blinds for mpc dot-product and shares them.  

The communication steps are as follows:

1. **Initialization of Matrices**
    - P2 samples a random seed $seed$ and sends:
        - $seed + 1$ → P0
        - $seed + 2$ → P1  
    - Using these seeds, both parties generate shares of the initial matrices $U$ and $V$:
        - P0 generates $U_0, V_0$.
        - P1 generates $U_1, V_1$.
    - Together, they satisfy:
    $
    U = U_0 + U_1, \quad V = V_0 + V_1
    $

2. **Oblivious Read (to obtain shares of $V[j]$)**
   - P2 generates blinds for each column of $V$ and shares them with P0 and P1.  
   - P0 and P1 hold their shares of the one-hot vector $e_j$.  
   - For each column $c \in [k]$, P0 and P1 run:
     $
     v_j[c] = \langle V[:,c], e_j \rangle
     $
     via Du-Attalah protocol.  
   - At the end, P0 holds $v_j^0$, P1 holds $v_j^1$.
   - So, vectors of length $n$ are sent for $k$ time for oblivious read by P2 to each P1 and P2. P1 and P2 exchange their blinded shares of length $n$ with each other for $k$ time as well.

3. **Secure Inner Product**

    - P2 provides a triple $(D,t,\alpha)$ of length $k$ to each party for computing shares of $\langle V_j, U_i \rangle$ via Du-Attalah. 
    - P1 and P2 also exchange their blinded values of length $k$ in the Du-Attalah protocol.


4. **Delta Computation**
    - There is no communication in delta computation as one of the parties(P0) adds 1 and indirectly P1 adds 0.

5. **Update Step (per coordinate)**

    - For each coordinate $t \in [k]$:  
        - P2 distributes a triple for Du-Attalah.  
        - P0 and P1 exchange their blinded values and do the MPC dot product.
    - Each party then updates its share.
    - So, a triple is sent $k$ times from P2 to P1 and P2 and P1 and P0 also exchange their values.

6. **Synchronization**

    - After each query:  
        - P0 sends a "ready" flag to P1.  
        - P1 replies with an "ack" flag.  
        - Both also send an acknowledgment to P2.  
    - This ensures **lockstep execution** and avoids deadlocks.

The **communication complexity** per query is:  
- $O(k)$ for oblivious read (to extract $v_j$),  
- $O(1)$ for inner product,  
- $O(k)$ for update step,  
- Small constants for synchronization.

Thus, a total of $O(q \cdot k)$ complexity.

---

## How to Build and Run

### Build with Docker
```bash
docker compose up --build > output.txt
```
This will build the docker container and execute the programs. The output can be seen in `output.txt`.

### Program Arguments
The `.env` files has program arguments and can be modified from there.

---
## Verification
A separate checker program `checker.cpp` verifies correctness. It does the following.
- Reconstructs U and V from shares (U_shares0.txt, U_shares1.txt, etc.).
- Reconstructs item indices j from party0.jshares and party1.jshares.
- Simulates the protocol in the clear: $u_{i\_new} = u_i + v_j · (1 – ⟨u_i, v_j⟩)$
- Compares computed rows with the updated rows recorded in share files.
- Reports **Correct** if updates match, **Mismatch** otherwise.
It can be run using following commands. The results can be seen in results.txt.
```bash
g++ checker.cpp -o checker
./checker > results.txt
```
