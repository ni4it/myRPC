# Top-level Makefile for the myRPC subproject.
#
# Builds both the client and the server.
#
# Targets:
#   all   - build every program
#   clean - clean every program
#   deb   - build every .deb package and collect them in ./packages

SUBDIRS = myRPC-client myRPC-server

.PHONY: all clean deb packages

all:
	@for d in $(SUBDIRS); do \
	  echo "==> $$d (all)"; $(MAKE) -C $$d all || exit 1; \
	done

clean:
	@for d in $(SUBDIRS); do \
	  echo "==> $$d (clean)"; $(MAKE) -C $$d clean || exit 1; \
	done
	rm -rf packages

deb: packages

packages:
	@mkdir -p packages
	@for d in $(SUBDIRS); do \
	  echo "==> $$d (deb)"; $(MAKE) -C $$d deb || exit 1; \
	  cp $$d/*.deb packages/ 2>/dev/null || true; \
	done
	@echo "All packages collected in ./packages:"
	@ls -1 packages
