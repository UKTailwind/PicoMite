GIT: GitHub from the PicoMite
=============================

This folder is for MMBasic's GIT command, in the PicoMitePC3, PicoMitePicoCalc and
WebMiteRP2350USB firmware after 8.00.00RC5. GIT keeps a folder of the card in step with a
repository on GitHub. Copy the folder to the A: drive as A:/git. The User Manual's section on
GIT, and the App User Guide's chapter, say how to set it all up.

  git.mod      the module GIT loads by itself (it may be in B:/git instead)
  cacert.pem   the root certificates GitHub's identity is checked against (Mozilla's, from
               curl's bundle: Mozilla Public License 2.0)

Setting up, once:
  1. Make a GitHub account and a repository at github.com.
  2. Make a fine-grained access token: your picture > Settings > Developer settings >
     Personal access tokens > Fine-grained tokens > Generate new token. Repository access:
     Only select repositories (yours). Permissions: Repository permissions > Contents:
     Read and write. Generate it and copy it (it begins github_pat_).
  3. Put the token alone on the first line of a text file named token (no extension) and
     copy it here, as A:/git/token. Anyone with the board can use it: give it only the
     repositories it needs, and delete it on GitHub if the board is lost.
  4. OPTION WIFI (once). The clock must be right, as GitHub's certificate's dates are
     checked: the PicoCalc and the WebMiteRP2350USB set it by NTP as they start; on a
     PicoComputer 3, OPTION RTC AUTO ENABLE keeps it, or WEB NTP sets it.

Then:
  CHDIR "B:/"
  GIT CLONE "yourname/yourrepo"      the repository into B:/yourrepo
  CHDIR "B:/yourrepo"
  GIT STATUS                         what has changed
  GIT PUSH "what I did"              the changes sent to GitHub as one commit
  GIT PULL                           changes made elsewhere brought in
  GIT LOG                            the latest commits

git.mod: MIT License (apps/git in https://github.com/UKTailwind/PicoMite, from the Colour
Maximite 2's).
