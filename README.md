# PulseML Studio — Native C++17 Data Science & Analytics Engine

**PulseML** is a full-stack, zero-GIL data science and statistical profiling web application built on a compiled **ISO C++17** backend paired with an interactive hardware-inspired web dashboard.

Instead of relying on slow interpreted scripts or external SQL databases, PulseML ingests raw CSV datasets directly into contiguous C++ memory vectors, computes Pandas-style `.describe()` statistics in microseconds, and streams JSON tensors to the browser for real-time visualization.

---

## Key Features
## Try Pulse-ML with a small CSV

Save these four lines as `sales.csv`, then drag the file into the Pulse-ML dashboard.

```csv
day,revenue
1,100
2,150
3,200
```

Check the summary for `revenue`. You should see a count of **3**, a mean of **150**, and a maximum of **200**. Switch to the line chart and look for two equal increases of **50**.

- **Bare-Metal C++17 Compute Engine:** Multi-threaded HTTP REST server (`cpp-httplib`) engineered for sub-millisecond data profiling without Python's Global Interpreter Lock (GIL).
- **Zero-Copy CSV Ingestion:** Drag-and-drop any `.csv` spreadsheet to automatically detect numeric features and compute `count`, `mean`, `std_dev`, `min`, `median`, and `max`.
- **Built-In Synthetic Telemetry Generator:** Uses Mersenne Twister (`std::mt19937`) distributions to generate realistic e-commerce ad spend, traffic, conversion rates, and daily revenue datasets on demand.
- **Interactive Visualization Studio:** Multi-mode Chart.js canvas supporting **Line Trends**, **Bar Series**, and **10-Bin Frequency Histograms** with automated skewness and volatility (CV) diagnostics.
- **Hardened Security & Cloud Ready:** Includes payload size caps, request timeouts, security headers, non-root Docker execution, and one-click deployment to **Google Cloud Run**.

---

## Project Architecture

```text
pulse-ml/
├── Dockerfile              # Builds and runs the C++ server
├── index.html              # Interactive dashboard
├── robots.txt
├── sitemap.xml
└── src/
    ├── httplib.h           # HTTP server library
    └── main.cpp            # CSV parser, statistics and API routes
```

## Run locally

From the repository root, compile the server with a C++17 compiler on Linux or macOS, then start it in the same directory so it can find `index.html`.

```sh
g++ -std=c++17 -O2 src/main.cpp -pthread -o pulseml
./pulseml
```

Open [the dashboard](http://localhost:8080) to explore the built-in sample. It generates 1,000 rows of e-commerce data, so you can try the charts before uploading a CSV.

To check the API from a second terminal, run the command below. The JSON response should include `"total_rows":1000` and a `stats` array with one entry per numeric column.

```sh
curl -fsS http://localhost:8080/api/sample
```
