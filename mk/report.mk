# make experiments | figures | report   (Phase 3)
.PHONY: experiments figures report

experiments: all
	./bin/vmtc --quiet experiment all --out=results

figures:
	python3 tools/report.py results

report: experiments figures
	@echo "open results/dashboard.html in a browser"
