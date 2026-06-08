# CI helpers

- `../.gitlab-ci.yml` — GitLab pipeline (build, test, package, deploy to Astra).
- `../.github/workflows/ci.yml` — GitHub Actions equivalent.
- `../scripts/run-tests.sh` — functional smoke test invoked by the `test` stage.

The `deploy` stage copies the built `.deb` packages to the Astra stands
(`astra-server`, `astra-client`) and installs them. Configure SSH access
to those hosts in the runner before enabling the manual deploy job.
