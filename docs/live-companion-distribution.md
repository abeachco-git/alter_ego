# Installing and managing GW2 Live

GW2 Live is an optional companion for Alter Ego that reads supported information directly from Guild Wars 2 while you play. It complements the ArenaNet API, which remains available for information not supplied by the companion. You can use Alter Ego without installing GW2 Live.

## Install from Alter Ego

1. Open Alter Ego settings in Nexus and expand **GW2 Live**.
2. Check for the available companion release and review the installation offer.
3. Approve the download and installation.
4. Enable GW2 Live if it is not already enabled.

Alter Ego downloads the companion from the [official GW2 Live releases repository](https://github.com/abeachco-git/live-releases/releases) and verifies the downloaded DLL before installing it. A new installation starts disabled. You do not need to restart the game to activate a compatible companion.

## Enable or disable GW2 Live

Use the GW2 Live controls in Alter Ego settings. Enabling starts the installed companion; disabling stops it without deleting the installed files. You can enable it again later, including without an internet connection if the installed DLL is compatible and intact.

When Live is unavailable, Alter Ego can use the ArenaNet API where supported and configured. API information may not reflect recent in-game changes immediately.

## Updates

Alter Ego checks for available releases after startup without interrupting gameplay. Updates require your approval before downloading the DLL. If the offered release changes before installation, you will need to approve the new offer.

A compatible update can activate in the current game session when Live is enabled. An explicitly selected manual installation is not silently replaced by a managed update. There is no automatic rollback to an earlier version.

## Manual installation

If you have a compatible Windows x64 GW2 Live DLL from a trusted source:

1. Expand **GW2 Live** in Alter Ego settings.
2. Select **Open companion folder**.
3. Copy the DLL into that folder as `GW2Live.dll`.
4. Select **Install local DLL**.
5. Enable Live if needed.

To install a different local version, replace the DLL in the companion folder and repeat the installation. Alter Ego verifies and installs a separate copy; it does not run the original file directly.

## Remove GW2 Live

Use the companion removal control in Alter Ego settings. Removal stops the companion and clears the installed selection. It does not delete the manual DLL you copied into the companion folder or unrelated Alter Ego data.

If the companion cannot shut down safely, Alter Ego reports the failure and disables Live gameplay access rather than forcibly unloading it. Lifecycle actions apply to the current game instance.

## Security

Only install DLLs from sources you trust. A DLL can execute code inside the game process. Managed downloads are checked against the official release checksum, and Alter Ego checks binary compatibility before activation. These checks verify integrity and compatibility; they are not independent proof of publisher identity.

## Troubleshooting and version information

If Live does not activate, check that it is enabled and that the installed companion is compatible with your Alter Ego version. Missing, damaged or incompatible files are not activated. Try reinstalling a trusted compatible release or explicitly enabling Live again after resolving the problem.

In Nexus settings, **Build Information**, directly above **Maintenance & Diagnostics**, shows Alter Ego's build and the running companion's version, Git commit, SHA-256 checksum and source. Hover over abbreviated values to see the full identifiers. An inactive retained module is identified separately.

A failed update check does not necessarily mean the installed companion has stopped working. Check the activation status separately from release discovery.
