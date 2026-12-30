`app.keystore` signs this project's APKs, with the usual debug passwords. It was
made for this project alone.

- Keep it. A build signed with another key doesn't install over the app on the
  phone, and removing that app deletes its saves.
- Whoever has it can sign an update that installs over yours. Don't put it in a
  public repository.
