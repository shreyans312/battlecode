# Battlecode 2026

C++20 bot for team **!ghaplebaaz**.

The starter follows visible pearls and countdowns while prioritising survival:

- never reverses into its neck;
- avoids visible bodies and kelp;
- prefers moves with multiple exits and more reachable space;
- avoids contested head-adjacent tiles and repeatedly visited loops;
- treats unseen portal exits as a last resort;
- keeps one long anchor dragon while other dragons split into bounded map coverage;
- uses a minimum-size emergency split when the team's last dragon is trapped.

Run the full bundled-map self-play check from the repository's parent directory:

```powershell
.\battlecode\test.ps1
```

Compare the working bot against the submitted v1 in both colours:

```powershell
.\battlecode\evaluate.ps1
```
