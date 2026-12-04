# A hand-written workload: an editor, a compiler job, a database and two batch scanners.
# Run:  ./bin/vmtc run --workload-file=workloads/mixed.wl --policy=clock

[process]
name       = editor
pattern    = zipf
vpages     = 256
ro_pages   = 32
ws         = 10
refs       = 5000
write_pct  = 15

[process]
name       = compiler
pattern    = locality
vpages     = 1024
ro_pages   = 64
ws         = 16
phase      = 600
refs       = 6000
arrival    = 200
write_pct  = 30

[process]
name       = database
pattern    = locality
vpages     = 2048
ro_pages   = 16
ws         = 24
phase      = 1500
locality_pct = 85
refs       = 7000
arrival    = 400
write_pct  = 40

[process]
name       = scanner
pattern    = sequential
vpages     = 48
ws         = 12
refs       = 4000
arrival    = 600
count      = 2
