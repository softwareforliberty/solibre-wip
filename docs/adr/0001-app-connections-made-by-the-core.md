# 1. The core makes each app's connection and hands it over as fd 3

An app has to be known by its manifest, so the core must tell which
connection is which app's. The core makes a connected `SOCK_SEQPACKET`
pair for every start, keeps one end as that app's connection and has the
process helper start the app with the other as descriptor 3, which the
toolkit's `Connect` uses; a connection taken on the app socket is
unidentified and gets no app menu and no tile. Identity then comes from
who made the socket, never from anything the app sends.

## Considered options

- The app connects to the app socket and names its app id: any process
  running as `app` could claim another app's identity, menus and Quit.
- The core matches the peer's pid against the pids it started: a pid can
  be reused between the helper's reply and the connection, and a child
  the app forks would inherit its identity.

## Consequences

- The app socket stays only for unidentified clients, such as the test
  client, and for apps started some other way, which get no app.
- The desktop is started the same way, with its own identity
  (`start-desktop`), so its extra rights also follow from the connection.
