# Helping with Earshine

Thank you. People and their agents are equally welcome. Whoever sends a change stands for it, however it was written.

**Something is wrong?** [Open an issue](https://github.com/seandearnaley/earshine/issues) with your system, the version (F1), what you did, and what happened. Please do not attach music that is not yours to share.
`earshine --report --seconds 20 FILE` prints what it measures while it plays. Look through that text before you post it: it can contain the names of your files.

**A security problem** goes the way in [SECURITY.md](SECURITY.md), not into an issue.

**A visual of your own** needs no change here. [docs/visuals.md](docs/visuals.md) says how to write one and give it to others. Earshine itself comes with few, on purpose.

**A change to Earshine:**

1. Read [PRODUCT.md](PRODUCT.md) first. The player comes before the visualizer, and the visualizer before the editor. What is marked "Decided" is settled. For anything larger, open an issue before you write it.
2. Write a test that fails without your change.
3. Run `sh tools/check.sh`. It checks, tests and builds everything, with the same command on every system. [README.md](README.md#build-it) says what it needs.
4. Words that people see are short and plain, and say what to do next. Comments say why, not what.
5. Open a pull request. GitHub then tests and packs it on macOS, Windows and Linux. What looks or sounds different needs a picture, or a sentence from someone who listened.

Your change is given under the [MIT licence](LICENSE).
