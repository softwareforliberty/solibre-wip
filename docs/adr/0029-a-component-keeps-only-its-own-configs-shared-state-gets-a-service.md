# 29. A component keeps only its own configs; shared state gets a service

The config service lets any app open any app id's configs but a reserved
one's (config-service R43), and Text Editor used that to read Files'
`sidebar` config. So a component now reads and edits only the configs of
its own app id, and state that several components share, such as the
pinned folders, gets a service that owns it: the service alone keeps that
state in the config service, under its own app id, and every other
component sees and changes it through the service (pinned-folders). This
keeps each config's schema, migrations and rules in the one component that
owns them, and lets a shared service check every change and send it live
to every client.

The gate checks this when the code is built: its `config-app-id` rule
refuses a config library open, outside the config bundle, whose app id
isn't the opening file's own bundle's (pinned-folders R50). The config
service can't enforce it while it runs until apps have identities of their
own, which waits for the sandbox vibe.

## Considered options

- **Let apps share a config by convention,** as Files and Text Editor did:
  every reader depends on the owner's schema and its migrations, and a
  reader that writes can store what the owner's rules forbid.
- **Shared app ids for shared state,** such as an `org.solibre.shared`
  config any app opens: the same problems, with no owner at all.
