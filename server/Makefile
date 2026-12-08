# Build and deploy the espressolog server.
#
#   make test           build the web app, then run all Go tests under the
#                       race detector
#   make build          native binary (development)
#   make sample         create $(SAMPLE_DB) with made-up shots, to look at
#                       the web app without a board (cmd/sample)
#   make build-linux    static linux binary, amd64 by default (pure-Go SQLite,
#                       so no CGO); DEPLOY_GOARCH=arm64 for e.g. a Raspberry Pi
#   make deploy         build-linux + install to $(HOST) + restart service
#
# The database lives on the target in /var/lib/espressolog/ and is never
# touched by a deploy.

HOST ?= root@espressolog.lan
# Architecture of the deploy target. Its own variable on purpose: a GOARCH
# exported in your shell must not change what `make deploy` installs.
DEPLOY_GOARCH ?= amd64
BIN  = espressolog-server

# DEPENDS ON web ON PURPOSE. internal/web/dist is gitignored, so in a clean
# checkout go:embed has no index.html and web.Handler() serves its own 404
# instead of the SPA fallback -- which silently breaks
# TestSiteRootAnswers200WithoutTheMarker, the test standing behind the
# X-Espressolog-Ingest marker. Without this prerequisite `make test` passes
# only on a machine that happens to have run `make web` before, which is
# exactly how that test stayed green locally while red in CI. The Vite build
# is ~0.5 s; the prerequisite is cheaper than the trap.
test: web
	go test -race ./...

# Build the Vite app and embed it: dist lands in internal/web/dist, which
# go:embed picks up on the next go build.
web:
	cd ../web && npm run build
	rm -rf internal/web/dist
	cp -R ../web/dist internal/web/dist
	touch internal/web/dist/.keep

build:
	go build -o $(BIN) ./cmd/espressolog

SAMPLE_DB ?= sample.db
sample:
	go run ./cmd/sample -db $(SAMPLE_DB)

build-linux:
	CGO_ENABLED=0 GOOS=linux GOARCH=$(DEPLOY_GOARCH) go build -trimpath -ldflags="-s -w" -o $(BIN)-linux ./cmd/espressolog

deploy: web build-linux
	scp $(BIN)-linux $(HOST):/usr/local/bin/$(BIN).new
	scp deploy/espressolog.service $(HOST):/etc/systemd/system/espressolog.service
	ssh $(HOST) 'mv /usr/local/bin/$(BIN).new /usr/local/bin/$(BIN) && systemctl daemon-reload && systemctl enable --now espressolog && systemctl restart espressolog && sleep 1 && systemctl is-active espressolog'

.PHONY: test web build sample build-linux deploy
