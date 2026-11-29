# cbftp-svn

FTP site automation tool: spreads releases across racing FTP sites and tracks their progress.

## Language

### Spread jobs

**Spread job**:
A release being pushed to a set of sites as one coordinated unit.
_Avoid_: spread race, release job

**Spread profile**:
The strategy a spread job uses: race (win per-site races), distribute (all sites get everything, no race urgency), prepare (stage sites, start racing later).
_Avoid_: mode, type

**Section**:
A category of releases on the sites, with its own skip list rules.
_Avoid_: category, channel

### Racing

**Race**:
The per-site competition on an affiliate site to be first to complete a release against other racers.
_Avoid_: contest

**Win (a race)**:
Completing the release on a site before any other racer completes it there.
_Avoid_: place, rank

**Local completion**:
All files of the spread job present on one site.
_Avoid_: site done

**Global completion**:
All racing sites at local completion for the spread job.
_Avoid_: job done

**File win**:
A release file on a site whose listing owner is our user — first racer to upload it keeps it.
_Avoid_: file won, owned file

**File loss**:
A release file on a site owned by another racer that appeared during the race window.
_Avoid_: missed file

**Owned percentage**:
Share of the release's files already present on a given site (any racer's uploads count).
_Avoid_: progress, completeness

### Gather jobs

**Gather job**:
A release pulled from multiple source sites to a local destination, all sources that have release files serving in parallel, complete only when every sfv file is CRC-verified locally and the nfo is present.
_Avoid_: pull job, collect job, multidownload

### Transfers

**In-memory transfer**:
Site-to-site transfer routed through the client's RAM instead of FXP (download fully into memory, upload from memory, free), used when either site has the `inmemorytransfer` flag; never touches local disk.
_Avoid_: cache, RAM transfer

**FXP**:
Server-to-server transfer between two sites; data flows directly between the servers, never through the client.
_Avoid_: site-to-site transfer

### API

**Localhost**:
API listening mode where the API accepts connections only from the local machine.
_Avoid_: local only, loopback mode

**All interfaces**:
API listening mode where the API accepts connections on every local network address.
_Avoid_: public, open, 0.0.0.0

**Custom IP**:
API listening mode where the API accepts connections only on one chosen local IP address.
_Avoid_: bind address, custom bind, subnet
