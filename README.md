# C UDP Network Time Synchronization with SDN (Ubuntu)

The **time synchronization application is written in C** and uses POSIX UDP sockets and pthreads. The Ryu SDN controller and Mininet topology are Python because those frameworks expose their supported APIs in Python; this does not change the fact that the client/server socket application is C.

## Requirements
- Ubuntu Linux (a VM is the most predictable setup; WSL2 can work, but Mininet/OVS networking may need extra setup)
- `gcc`, `make`, `iproute2`
- For full SDN: Mininet, Open vSwitch, and a Ryu-compatible Python environment
- Optional congestion tool: `iperf3`

## 1. Build the C programs

```bash
sudo apt update
sudo apt install build-essential make mininet openvswitch-switch iproute2 iperf3 git
make
```

This produces `bin/server` and `bin/client`.

## 2. Test UDP locally first

Terminal 1:

```bash
./bin/server --host 127.0.0.1 --port 5005
```

Terminal 2:

```bash
mkdir -p results
./bin/client --server 127.0.0.1 --port 5005 --count 30 --client-id local1 --output results/local1.csv
```

Summarize manually with a spreadsheet or use `column -s, -t results/local1.csv | less -S`. You can also run `./scripts/run_local_test.sh` for a short local test.

Test artificial server processing delay by stopping the server and restarting it with:

```bash
./bin/server --host 127.0.0.1 --port 5005 --processing-delay-ms 20
```

## 3. Start the SDN controller and Mininet

Ryu is an SDN controller framework and is written in Python; it is separate from the C socket application. Install it in a Python environment compatible with your Ubuntu release. For example, in a virtual environment:

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -U pip setuptools wheel
pip install ryu
```

From the project root, terminal 1:

```bash
sudo -E .venv/bin/ryu-manager sdn/time_sync_controller.py --ofp-tcp-listen-port 6653
```

Terminal 2:

```bash
sudo mn -c
sudo -E python3 topology/mininet_topology.py
```

**Important:** use the absolute project path in the Mininet commands below, and ensure the files/binaries are visible inside Mininet host namespaces. A convenient approach is to keep the project in `/home/your-user/udp_time_sync_c` and build it there. Set `PROJECT=/home/your-user/udp_time_sync_c` in the shell outside Mininet for reference.

Inside the Mininet CLI, start the server:

```text
mininet> h1 /ABSOLUTE/PATH/udp_time_sync_c/bin/server --host 10.0.0.1 --port 5005 > /tmp/server.log 2>&1 &
```

Run each client in a separate Mininet host:

```text
mininet> h2 /ABSOLUTE/PATH/udp_time_sync_c/bin/client --server 10.0.0.1 --port 5005 --count 50 --client-id h2 --output /tmp/h2.csv
mininet> h3 /ABSOLUTE/PATH/udp_time_sync_c/bin/client --server 10.0.0.1 --port 5005 --count 50 --client-id h3 --output /tmp/h3.csv
```

Replace `/ABSOLUTE/PATH/udp_time_sync_c` with your actual path. To make results easy to retrieve, the `/tmp/h2.csv` and `/tmp/h3.csv` paths are on the machine's filesystem only if the host namespaces share that path; if not, write to a shared project directory or use `mininet> h2 cat /tmp/h2.csv` and redirect the output from the Mininet CLI as appropriate.

## 4. Measurements and calculations

Each request carries client timestamp `T1`; the server records receive timestamp `T2` and send timestamp `T3`; the client records receive timestamp `T4`.

- Network round-trip delay: `((T4 - T1) - (T3 - T2)) * 1000` ms
- Estimated server-minus-client clock offset: `((T2 - T1) + (T3 - T4)) / 2 * 1000` ms
- Estimated error: absolute value of the estimated offset

The optional `--simulated-offset-ms N` parameter offsets the client's timestamps by a known amount, so the CSV includes `absolute_estimation_error_ms` against the known simulated ground truth. It simulates clock skew for the experiment; it does not change the Linux system clock. The estimator assumes roughly symmetric forward and return network delay.

## 5. Required experiments

1. **Baseline:** run h2 and h3 clients without extra load.
2. **Multiple clients:** start h2 and h3 around the same time; the C server creates a detached worker thread per request.
3. **Controlled network delay:** at the Mininet CLI, apply delay to a client egress link, then rerun the client:
   ```text
   mininet> h2 tc qdisc replace dev h2-eth0 root netem delay 40ms
   ```
   Remove the added delay afterward:
   ```text
   mininet> h2 tc qdisc del dev h2-eth0 root
   ```
4. **Server processing delay:** restart the server with `--processing-delay-ms 20` and compare RTTs.
5. **Congestion:** run a background `iperf3` flow between suitable hosts while time-sync clients run. Install `iperf3` on the Ubuntu host. Confirm traffic reaches the switch and compare baseline/load CSVs.
6. **SDN interaction:** inspect Ryu logs for `SYNC traffic classified`. The controller matches UDP destination port 5005 and installs a flow at priority 300; ordinary learned forwarding rules use priority 10.
7. **Repeatability:** run each experiment at least three times and compare mean RTT, maximum RTT, mean absolute estimated offset, loss/timeouts and ground-truth estimation error.

## 6. Requirement mapping

- UDP protocol and timestamp exchange: `src/server.c`, `src/client.c`
- Multiple clients/concurrency: UDP server plus pthread worker per request
- Delay/error calculations and CSV output: `src/client.c`
- Controlled delay/congestion: Mininet `tc netem`, link bandwidth and optional `iperf3`
- SDN control: `sdn/time_sync_controller.py` (Ryu/OpenFlow 1.3)
- Mininet topology: `topology/mininet_topology.py`
- Reproducibility: Makefile and commands in this README

## 7. Important SDN/QoS note

OpenFlow rule priority selects which matching rule is applied. It does not automatically guarantee that sync packets receive preferential queue scheduling. The supplied controller classifies UDP/5005 traffic with a higher-priority flow rule. If the instructor expects actual QoS scheduling, configure Open vSwitch QoS queues and map the synchronization flow to a queue as an additional experiment.

## 8. Limitations

This is an educational NTP-like estimator, not a replacement for NTP/PTP. Clocks on the server and client hosts should be reasonably aligned for offset interpretation. The simulated offset parameter provides controlled ground truth for testing. No code here changes the operating-system clock.
