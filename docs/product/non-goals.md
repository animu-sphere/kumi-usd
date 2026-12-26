# Non-goals

KumiUSD does not aim to:

- port the Python/Qt implementation of usdview, or match all of its features and UI in the first release;
- reimplement OpenUSD, Hydra, Kumihimo, or existing file format decoders and renderers;
- require a particular renderer, or guarantee a fast path for every plugin;
- start out as a DCC tool, physics simulator, avatar editor or package manager;
- treat "zero copy" as a success criterion in itself. Necessary copies and explicit CPU readback are acceptable;
- build a particular LLM provider or agent protocol into the core of the application.
