# Owner-only artifact transfer: Ubuntu → Android

## Current status and consent boundary

Verified on the Ubuntu development host:

- Source: `/home/oshahin/lapis-device-tree-bootstrap/artifacts/.gpu-k437-isolated-lods.T9OWbD/k437-isolated-lodsa.img`
- Size: **67108864 bytes**
- SHA-256: `93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb`
- Android destination: `/sdcard/Download/LapisLab/images/k437-isolated-lodsa.img`

The available Drive browser session reached Google sign-in, not My Drive.
No authenticated Drive mount or rclone setup was found in the checks made.
Tailscale is installed but needs sign-in and reported no peers; no active
SSH service or socket was found. This does not establish that every possible
private route is absent, but none was verified usable off-network.
Codex Remote connectivity is not an Android file-transfer path.
No service was enabled, folder or share created, credentials read, or
artifact uploaded. The image was not rebuilt or changed.

**Recommended route:** a personal My Drive folder restricted to the owner's
Google account. Restricted Drive access is account-based, not client-side
end-to-end encryption. Use only for payloads the owner explicitly
authorizes for Drive. Do not reuse a shared folder, inherit permissions
from a shared parent, use a work/school Shared drive, or turn on link
sharing. Consent to prepare this workflow is not consent to upload
K437, and approval for one image does not authorize later uploads.

## Phone steps

1. In the Drive app, switch to the personal Google account that should own
   the image. In **My Drive**, create **LapisLab Private Artifacts** at
   the top level. Do not use a Shared drive or a folder somebody else owns.
2. Open the folder's **Manage access**. Under **General access**, keep
   **Restricted**. Under people with access, check only you, the owner,
   appear; remove no existing permissions on items used by other people.
   If the new folder is not owner-only, stop and choose a different folder.
   [Google's Android access guidance](https://support.google.com/drive/answer/7166529?co=GENIE.Platform%3DAndroid&hl=en).
3. Reply explicitly if you approve uploading **only**
   `k437-isolated-lodsa.img` to that owner-only folder. Signing in on the
   phone does not sign in the separate upload browser. If needed after
   approval, authenticate in the upload browser through a secure sign-in
   handoff, as the same account. Never paste passwords, MFA codes,
   access tokens, cookies, or recovery codes into chat. If that sign-in
   cannot be completed remotely, use a trusted signed-in session on the
   Ubuntu host when available; do not expose it to make this work.
4. After the uploader confirms the exact folder access and the completed
   upload, open the file in Drive on Android and choose **More → Download**.
   In Files, move the downloaded file into **Downloads → LapisLab → images**
   using the exact name above. If a file with that name already exists,
   compare it before replacing anything. [Google's download guidance](https://support.google.com/drive/answer/2423534?co=GENIE.Platform%3DAndroid&hl=en).
5. Verify the complete bytes with Termux. This doesn't need root, writes
   nothing and does not reboot. If normal Termux cannot read Downloads,
   use the existing Android file permission flow or the read-only
   dry-run in the [K437 instructions](../ui-k437-isolated-lods/README.md#mobile-workflow).

```sh
test "$(stat -c %s /sdcard/Download/LapisLab/images/k437-isolated-lodsa.img)" = 67108864 &&
printf '%s  %s\n' 93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb /sdcard/Download/LapisLab/images/k437-isolated-lodsa.img |
sha256sum -c
```

Only an `OK` after both checks is a verified transfer. Stop if either check
fails. The phone can remain on stock Android throughout. Verification is
not approval to flash. For the next build, repeat verification and obtain
approval for that exact filename and digest. Keep digest manifests and
sanitized reports in Git, never raw images, stock backups or private logs.
Return a SWEETLOG through the owner's private Dot chat as exercised with
K436. If an already-authenticated private connection later becomes available,
use it instead of introducing new Internet listeners or router rules.
