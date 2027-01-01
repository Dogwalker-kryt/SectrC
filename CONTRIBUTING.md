# Contributing to SectrC

Thanks for helping! Bug reports, ideas and code are all welcome. Please also read the [Code of Conduct](CODE_OF_CONDUCT.md).

## Reporting a bug

Open an [issue](https://github.com/Dogwalker-kryt/SectrC/issues) with:

- the output of `sectrc --version`
- the exact command you ran and everything it printed
- your distribution and the kind of disk (NVMe, SATA, USB stick, …)
- what you expected to happen

Remove serial numbers and anything else private from the output first.

If a bug can **destroy data**, for example a wrong disk gets picked or a check gets skipped, put that in the title.

## Suggesting something

Open an issue before you write a bigger feature, so nobody works for nothing. For small fixes you can send a pull request right away.

## Sending code

1. Fork the repository and make a branch.
2. Install the dependencies, see [Build from source](README.md#build-from-source).
3. Write your change and follow [CODE_RULES.md](CODE_RULES.md).
4. If you change `--overwrite`, `--clone` or `--flash-iso`, add or change a test in `tests/`. The other options have no tests.
5. Run `make` and `make test`. Both have to work without errors or new warnings.
6. Open a pull request, say what it changes and why.

Keep a pull request to one topic. Two small ones are easier to review than one big one.

## Testing

`make test` checks `--overwrite`, `--clone` and `--flash-iso`. It only uses fake drives and needs no root, so it can't touch your real disks.

If you try `--overwrite`, `--clone` or `--flash-iso` for real, use a disk you don't need. Check the name with `sectrc --list` first, and don't use `-y`.

Say in the pull request what you tested on real hardware and what you didn't.

## Commit messages

The commit message decides the next version number:

| Start of the message | Use it for | Version |
|---|---|---|
| `feat:` | something new | minor |
| `fix:`, `refactor:`, `docs:`, `test:` | everything else | patch |
| `feat!:` or `BREAKING CHANGE:` in the body | something that worked before works differently now | major (minor while below `1.0.0`) |

More about this in [Versioning](README.md#versioning).

## License

SectrC uses [Apache-2.0](LICENSE). Code you contribute is under the same license.
