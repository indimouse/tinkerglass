# HAM trace (`olex_hamtrace`), diagnostic only

Logs every file lookup of `dji_glasses` whose path contains "ham" (any case) and every storage
folder it lists, to find out whether the stock UI is what checks for the FCC marker file
`ham_cfg_support`. It changes nothing: every call goes on to the real function unchanged. At most
300 lines per session.

```sh
copy the folder to tinkerglass/mods/olex_hamtrace
./tg dev build --only=olex_hamtrace
./tg dev push olex_hamtrace --experimental      # RAM only: a reboot or `./tg dev push --undo` removes it
# with ham_cfg_support on the card: turn the drone on and let it link
./tg logs --mod=olex_hamtrace --since=session
```
