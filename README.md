# TP Multithreading — Calcul distribué Python / C++

Projet réalisé dans le cadre du TP de multithreading et calcul distribué.

L'objectif est de mettre en place une architecture **Boss / Minion** permettant de distribuer la résolution de systèmes linéaires $Ax = b$ (matrices denses aléatoires de taille comprise entre $300$ et $3000$), d'abord entièrement en Python, puis avec un worker C++ (`Eigen` + `OpenMP`) relié au reste du pipeline via un proxy HTTP/JSON.

---

## Architecture du projet

```
+-----------+       (BaseManager :50000)       +-------------+
|  boss.py  |  --->   task_queue (tasks)  ---> |  minion.py  |  (Worker Python / NumPy)
|           |  <---  result_queue (res)   <--- |             |
+-----------+                                  +-------------+
                          ^       |
                          |       v
                    +------------+       HTTP / JSON (:8000)       +---------------+
                    |  proxy.py  |  <--------------------------->  |  low_level    |  (Worker C++ / Eigen)
                    +------------+                                 +---------------+
```

### Détail des fichiers

- `task.py` : définit la classe `Task` (génération aléatoire de $A \in \mathbb{R}^{n \times n}$ et $b \in \mathbb{R}^n$, résolution de $Ax = b$ via `np.linalg.solve`, mesure du temps de calcul, et conversion JSON avec `to_json()` / `from_json()`).
- `manager.py` & `Queue_Client.py` : serveur `BaseManager` écoutant sur le port `50000` (`authkey=b"abracadabra"`) qui partage les deux files `task_queue` et `result_queue`, et classe `QueueClient` utilisée par les clients Python.
- `boss.py` : crée 10 tâches, les pousse dans `task_queue` puis récupère les résultats dans `result_queue` en affichant le temps de résolution de chaque tâche.
- `minion.py` : worker Python qui récupère les tâches dans `task_queue`, exécute `task.work()` et renvoie le résultat dans `result_queue`.
- `proxy.py` : serveur HTTP (`HTTPServer` sur le port `8000`) faisant le pont entre le `QueueManager` Python et le worker C++ :
  - `GET /` : lit une tâche dans `task_queue` et la renvoie sérialisée en JSON ;
  - `POST /` : reçoit la tâche résolue en JSON, la reconstruit avec `Task.from_json()` et la pousse dans `result_queue`.
- `low_level.cpp` : worker C++ utilisant `cpr` pour les requêtes HTTP, `nlohmann/json` pour la sérialisation/désérialisation, `Eigen` pour résoudre $Ax = b$ (`partialPivLu().solve(b)`) et `OpenMP` pour le multithreading.
- `test_task.py` : tests unitaires (produit matrice-vecteur et sérialisation/désérialisation JSON de `Task`).

---

## Prérequis et installation

- Python $\ge 3.14$ avec [`uv`](https://docs.astral.sh/uv/)
- `cmake` $\ge 3.14$ et un compilateur C++17 supportant OpenMP (`g++`)

Installer les dépendances Python :

```bash
uv sync
```

Lancer les tests unitaires :

```bash
uv run python -m unittest test_task.py
```

---

## Compilation du worker C++ (`low_level`)

Les dépendances C++ (`nlohmann_json`, `cpr` et `Eigen`) sont récupérées automatiquement via `FetchContent` dans `CMakeLists.txt`.

```bash
cmake -B build -S . -DCPR_CURL_USE_LIBPSL=OFF && cmake --build build
```

> Pour recompiler après une modification de `low_level.cpp`, on peut aussi lancer :
> ```bash
> uv run cmake --build build
> ```

---

## Exécution

### 1. Mode 100 % Python (`minion.py`)

Ouvrir 3 terminaux dans le dossier du projet :

```bash
# Terminal 1 : serveur de files
uv run python manager.py

# Terminal 2 : worker Python
uv run python minion.py

# Terminal 3 : envoi des tâches
uv run python boss.py
```

### 2. Mode hybride Python + C++ (`low_level` via `proxy.py`)

Ouvrir 4 terminaux dans le dossier du projet :

```bash
# Terminal 1 : serveur de files
uv run python manager.py

# Terminal 2 : passerelle HTTP <-> files Python
uv run python proxy.py

# Terminal 3 : worker C++
./build/low_level

# Terminal 4 : envoi des tâches
uv run python boss.py
```

On peut également limiter le nombre de threads utilisés par Eigen via OpenMP :

```bash
OMP_NUM_THREADS=4 ./build/low_level
```

### 3. Mode hybride simultané (`minion.py` + `low_level`)

Les files `task_queue` et `result_queue` étant accessibles simultanément par plusieurs clients, il est possible de lancer les deux workers en parallèle (5 terminaux) afin qu'ils se répartissent dynamiquement les tâches :
```bash
# Terminal 1 : serveur de files
uv run python manager.py

# Terminal 2 : passerelle HTTP <-> files Python
uv run python proxy.py

# Terminal 3 : worker Python
uv run python minion.py

# Terminal 4 : worker C++
./build/low_level

# Terminal 5 : envoi des tâches
uv run python boss.py
```
---

## Étude des performances (TP4)

Les mesures ci-dessous ont été réalisées sous Linux sur un **Intel Core i7-13700** (8 cœurs logiques), en fixant **10 tâches identiques de taille `size=2000`** (`np.random.seed(42)` dans `boss.py`) afin de comparer les différentes configurations dans les mêmes conditions.

### 1. Eigen (C++) vs NumPy (Python) et impact de la sérialisation JSON/HTTP

| Configuration | Temps de calcul pur (moy. / tâche) | Somme calcul pur (10 tâches) | Temps global ressenti par `boss.py` |
| :--- | :---: | :---: | :---: |
| NumPy (`Task.work()` seul, sans IPC) | **0.0444 s** (0.0363 s – 0.0575 s) | 0.4443 s | — |
| Python (`boss.py` + `minion.py` via `manager.py`) | **0.0809 s** (0.0326 s – 0.3511 s)* | 0.8086 s | **1.6842 s** |
| C++ (`boss.py` + `proxy.py` + `low_level`, `partialPivLu`, 8 threads) | **0.1537 s** (0.1163 s – 0.2435 s) | 1.5365 s | **38.9503 s** |

*\*Dans le cas `boss.py` + `minion.py`, les deux premières tâches (0.1221 s et 0.3511 s) subissent la contention CPU pendant que `boss.py` génère encore les 10 matrices aléatoires ; les tâches suivantes descendent entre 0.0326 s et 0.0693 s.*

**Observations :**
- **Calcul pur :** NumPy (`np.linalg.solve`) est environ **3.5x plus rapide** que `low_level` (`partialPivLu()` avec les options par défaut de CMake). Cela s'explique par le fait que NumPy s'appuie sur les noyaux BLAS/LAPACK d'OpenBLAS compilés avec les instructions vectorielles AVX2/FMA, alors que la compilation CMake par défaut (`-O3` sans `-march=native`) n'exploite pas ces extensions SIMD sur Eigen.
- **Temps global ressenti par `boss.py` :** En passant par `proxy.py` + `low_level`, le temps global monte à **38.95 s** alors que le calcul C++ pur ne représente que **1.54 s** (~4 % du temps total). Les ~37.4 s restants (~96 %) viennent du coût de sérialisation/désérialisation JSON d'une matrice $2000 \times 2000$ (4 millions de `double` par tâche convertis en listes Python `tolist()`, encodés en texte JSON, transférés en HTTP sur `BaseHTTPRequestHandler`, puis parsés et re-sérialisés avec `nlohmann::json` côté C++). À l'inverse, `minion.py` échange directement des objets `Task` en binaire (pickle) via `BaseManager` et termine les 10 tâches en **1.68 s**.

---

### 2. Comparaison des solveurs Eigen (`size=2000`, 10 tâches, 8 threads)

| Solveur Eigen | Temps calcul moy. / tâche | Min – Max | Somme calcul (10 tâches) | Temps global `boss.py` | Facteur vs `partialPivLu` |
| :--- | :---: | :---: | :---: | :---: | :---: |
| `partialPivLu()` | **0.1537 s** | 0.1163 s – 0.2435 s | 1.5365 s | 38.9503 s | x1.0 |
| `householderQr()` | **0.5364 s** | 0.5283 s – 0.5490 s | 5.3643 s | 42.4474 s | x3.5 |
| `colPivHouseholderQr()` | **1.7622 s** | 1.6973 s – 2.1366 s | 17.6222 s | 56.5174 s | x11.5 |

**Observations :**
- `partialPivLu()` (décomposition LU avec pivotage partiel) est de loin la méthode la plus rapide pour des matrices carrées denses inversibles aléatoires.
- `householderQr()` (décomposition QR) effectue environ deux fois plus d'opérations flottantes que LU et est ici **3.5x plus lente**.
- `colPivHouseholderQr()` (QR avec pivotage de colonnes) est **11.5x plus lente** à cause du coût du choix de pivot à chaque étape et d'une parallélisation moins favorable ; elle n'est intéressante que lorsque la matrice risque d'être singulière ou très mal conditionnée.

---

### 3. Influence du multithreading OpenMP (`partialPivLu()`, `size=2000`, 10 tâches)

La valeur retournée par `Eigen::nbThreads()` correspond bien à la variable d'environnement `OMP_NUM_THREADS` (et vaut `8` par défaut sur cette machine) :

| Variable `OMP_NUM_THREADS` | `Eigen::nbThreads()` | Temps calcul moy. / tâche | Somme calcul (10 tâches) | Temps global `boss.py` | Speedup calcul vs 1 thread |
| :--- | :---: | :---: | :---: | :---: | :---: |
| `OMP_NUM_THREADS=1` | 1 | **0.2823 s** | 2.8230 s | 40.0076 s | x1.00 |
| `OMP_NUM_THREADS=4` | 4 | **0.1308 s** | 1.3084 s | 38.5775 s | **x2.16** |
| Par défaut (non défini) | 8 | **0.1537 s** | 1.5365 s | 38.9503 s | x1.84 |

**Observations :**
- Passer de 1 à 4 threads divise le temps de résolution pur par plus de 2 (**0.2823 s** $\rightarrow$ **0.1308 s** par tâche).
- Avec 8 threads (valeur par défaut), les performances diminuent légèrement par rapport à 4 threads (**0.1537 s** en moyenne) : sur des matrices de taille $2000 \times 2000$, le surcoût de synchronisation OpenMP et la saturation de la bande passante mémoire (plus la concurrence avec les processus Python actifs) limitent le passage à l'échelle au-delà de 4 threads.
- Au niveau global (`boss.py`), le gain entre 1 thread (`40.01 s`) et 4 threads (`38.58 s`) reste marginal (~1.4 s sur ~39 s), confirmant que la communication HTTP/JSON est le principal facteur limitant de l'architecture actuelle.
