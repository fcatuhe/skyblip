# server

[skyblip.eu](https://skyblip.eu) runs as one Rails app on the crooz server. Every command here runs from this directory, not from the repo root.

## Running it

```sh
mise trust && mise install   # Ruby, and fnox
bin/setup                    # gems, the databases, then bin/dev
bin/dev                      # http://skyblip.localhost:8119 (PORT overrides, refuses localhost)
bin/ci                       # the gate before handoff, the checks CI runs as separate jobs
bin/rails test:system        # Cuprite, on the Chrome or Chromium it finds, BROWSER_PATH otherwise
bin/screenshots              # retake the device screens off the firmware next door
```

Rails 8.1 on Ruby 4, SQLite with Solid Cache and Queue, Hotwire over Propshaft and Importmap, Minitest with Cuprite for system tests and VCR for GitHub, Kamal to deploy ([deployment.md](deployment.md)).

Tests that reach GitHub replay a cassette from `test/vcr_cassettes/github/`, system tests included: the app server runs in the test process, so the cassette a test inserts answers the request a Turbo Frame makes. `CASSETTES_RECORD=1` records them again against the real API.

## Credentials

The credentials keys live in Bitwarden, in the secure note `skyblip-repository`, which [fnox](https://fnox.jdx.dev) reads through the `bw` CLI as `fnox.toml` maps it. It is named after the repository rather than `skyblip` alone because `bw` finds an item by searching names, usernames and URLs, and a login for the site would match too.

- `config/master.key` decrypts the development credentials, `config/credentials.yml.enc`, and stays on disk. The dotfiles bootstrap writes it from the note's `RAILS_DEVELOPMENT_KEY`, mode 600. A worktree has none, so [`paseo.json`](../paseo.json) runs `bin/setup --skip-server` in each new Paseo worktree to link it from the main checkout (run it by hand outside Paseo).
- The production key never touches the disk. It is the note's `RAILS_PRODUCTION_KEY`, which `mise.toml` grants to two tasks only, as `RAILS_MASTER_KEY`, the name Rails and Kamal read: `mise run kamal ...` and `mise run credentials:production`. Rails reads `RAILS_MASTER_KEY` before any key file, whatever the environment, so it must never reach a development command, and nothing else sees it: not the shell, `mise env`, the shims, or an agent. The tasks' output shows it as `[redacted]`, except the credentials editor, which needs the terminal.

The production credentials are `config/credentials/production.yml.enc`. Edit them with `mise run credentials:production`: Rails finds the key in the environment and writes no key file. The GitHub `server_production` environment holds the same key as `RAILS_MASTER_KEY`.

## First admin

There is no sign-up. Create the first admin in the production console, `mise run kamal console`:

```ruby
User.create!(first_name: "[first name]", last_name: "[last name]", email: "[email]", password: "[password]", role: :admin)
```

## Activation

The server key signs every identity message a unit trusts. Its seed, 64 hexadecimal characters from `openssl rand -hex 32`, lives in the production credentials alone, added with `mise run credentials:production`:

```yaml
identity:
  server_private_key: [seed]
```

Its public half must match `firmware/keys/server.pub`, id `8c06724d`, which the admin `Units` page also shows after a deploy. To read it before one, in your own terminal:

```sh
read -rs seed && ruby -ropenssl -e 'k = OpenSSL::PKey.new_raw_private_key("ED25519", [ARGV[0]].pack("H*")).raw_public_key; puts k.unpack1("H*"), OpenSSL::Digest::SHA256.digest(k)[0, 4].unpack1("H*")' "$seed"; unset seed
```

## Deploying

[deployment.md](deployment.md).

## License

MIT, see [`LICENSE`](LICENSE), the same license as the repository root. The web fonts in `app/assets/fonts/` are under the SIL Open Font License, each with its text beside it ([`NOTICE.md`](../NOTICE.md)).
