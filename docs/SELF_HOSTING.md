# Self-host Pulse for an offline phone

Nothing is hosted as part of the repository. This is a single-owner service. Choose a Linux server or another computer that stays on when your Mac is off. An offline phone can chat with the last successfully downloaded lessons. It needs connectivity for new lessons and the first setup.

## 1. Prepare a private server

Use Node 24, Python 3.9+, Make and Zig 0.13.0. In a source checkout, run `make cloud` to build the compact browser app and server module without downloading the optional Quran corpus. The portable zip includes these prebuilt files.

Create a new random password just once. Store it in your password manager. Do not commit the password or copy it into a URL. These commands refuse to overwrite an existing secret.

```sh
umask 077
mkdir -p state
python3 -c 'import secrets; open("state/password","x").write(secrets.token_hex(24)+"\n")'
node cloud/server.mjs
```

Open http://127.0.0.1:8787 on that machine. Use the username `pulse` and the generated password. The loopback server keeps its database in `state/pulse.sqlite3`. It checks for new public lessons on startup and once a minute. A provider can request a longer delay. Set `PULSE_COLLECT=off` to run a read-only server. Keep the process running with the service manager you use on the host.

## 2. Optional Docker Compose

Run `make cloud` and create the password as above. Stop any foreground server using port 8787. The image uses Node 24, a dedicated non-root account and a named persistent volume. Grant the container’s user, UID 1000, read access to the password through your host’s secret manager or file permissions. Avoid granting access to other users.

```sh
docker compose up -d --build
docker compose logs --tail=20 pulse
docker compose stop
docker compose start
```

The container uses its named volume, separate from a foreground server's local database. Retain this volume on upgrades. Back up SQLite with a consistent database backup. A disk failure or a removed volume can destroy the archive.

## 3. Enable phone access

Point a domain you control at the server. Put an HTTPS reverse proxy in front of the loopback endpoint. For example, this Caddy configuration uses your actual domain in place of the example.

```caddyfile
study.example.org {
    reverse_proxy 127.0.0.1:8787
}
```

Keep the Node port on loopback. Forward authorization headers and avoid logging them. Remote phones require HTTPS for service workers. The app has one shared library per installation and no separate user accounts. Use a trusted device and a private browser profile. Anyone with the password can read the library.

On your phone, open the HTTPS address while connected and sign in. Select **Learn** and wait for **App saved for offline use** and a lesson count. Choose **Sync now** to check again. Add the app to your home screen, open that installed copy online and repeat the check, since browsers can isolate its storage. Test by turning on airplane mode, reopening Pulse and asking about one of the downloaded subjects.

The phone requests only the lesson feed. Each page has up to 50 records. The browser saves rows before advancing its cursor and checks again on return, reconnection and each visible minute. Hidden or closed mobile browsers cannot guarantee a background download. The first sync copies the full archive. Later syncs add records. Personal chats, passwords and relevance ratings are excluded. A local deletion does not remove an item from the server. Clearing site data can force a new download.

## 4. Import earlier Mac research

Use the [Mac backup command](BACKGROUND.md) and transfer only the backup to the server over a private channel. Stop the foreground server during import. Do not upload a database, application launcher or credentials to a public repository. The importer validates records and ignores an identical topic and timestamp on replay.

```sh
node cloud/import.mjs /private/path/to/backup.sqlite3
```

For Compose, mount the backup read-only at an accessible path on a one-off container and run the same script against the named volume. A one-time import does not mirror later changes from a separate Mac worker. Use the always-on host as your primary collector for new lessons.

## 5. A single file without hosting

After a full build, run `python3 tools/snapshot.py "/path/to/library.sqlite3"`. For a compact-only build append `--app Pulse-Chat`. Transfer `dist/private/Pulse-Offline.html` privately to your phone. A browser with JavaScript, WebAssembly and IndexedDB must be able to open local HTML. Some phone file viewers only preview documents. The snapshot includes public-source lessons and is fixed at export time. Export another copy to update it.
