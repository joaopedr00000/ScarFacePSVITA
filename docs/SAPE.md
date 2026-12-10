# SAPE B003: independent workload lab

This is a native diagnostic, not the Scarface game. It uses a bounded FIFO per priority, shared work queue, sleeping workers, measured task times, and an owner-supplied background budget. The two normal workers run on CPU1/2 on Vita. CPU3 is optional: a pinned thread must actually execute there, then a lower-priority third worker can consume only normal/background jobs. Critical jobs never depend on CPU3. No plugin installation or clock changes.

Main/game affinity is not changed yet; rendering submission ownership and original guest execution remain separate integration gates. The shared queue provides dynamic job distribution, not per-worker deque stealing or arbitrary migration of guest functions. Background work is paused when the frame exceeds budget, then admitted when slack returns; estimates must be supplied by the owner. Split long jobs into small independent chunks. The budget is admission control, not preemption or a hard deadline. No claims of game FPS.

The lab checks serial versus parallel results, blocked background jobs, eventual completion, per-worker counts, CPU samples, timings and queue high water. It runs the two-worker baseline and the optional three-worker path if CPU3 is actually available. Host CI cannot test physical CPU3 access. The VPK has a separate title ID (SCFLAB003), writes ux0:data/scarface/lab/sape-b003.log and exits. No proprietary assets.

## Hardware test
1. Download the VPK from the successful VitaSDK lab workflow artifact, extract the ZIP and install with VitaShell.
2. Run the lab without CapUnlocker. Retrieve the log. It may show a black screen briefly: there is no graphical frontend.
3. If CapUnlocker is already configured, repeat with it active and save the previous log before rerunning. Do not install a plugin solely for the test.
4. Compare CPU3 detection, results, worker busy time and elapsed time. These are synthetic measurements, not game performance.

## Later integration
Wire actual Xita asset decoding, verified native math and independent geometry preparation into the pool; keep GPU submission and guest state changes on their owners. Profile workloads and adapt cost estimates. PGO/LTO, NEON, GXM, texture cache, resolution scaling and Remastered are separate experiments requiring actual gameplay. No synthetic substitute for XBE validation.
