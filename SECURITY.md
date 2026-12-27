# Security

Please report vulnerabilities privately, through [GitHub's advisory page](https://github.com/ChloeVPin/Bloodcast/security/advisories/new), not in a public issue.

Only the latest release gets fixes.

From 0.1.1 on, GitHub builds the releases and records which commit each zip came from. Check yours with the [GitHub CLI](https://cli.github.com):

```sh
gh attestation verify Bloodcast-0.1.2.zip --repo ChloeVPin/Bloodcast
```
