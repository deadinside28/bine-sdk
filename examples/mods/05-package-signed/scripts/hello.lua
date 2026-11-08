-- bine signed package example (docs/mods/packages.md). A script may log while it loads; there is
-- no hook here, so this package is harmless in any game and shows that the package was applied.
require_api(1)
log("signed package loaded, mods API", bine.api_version)
