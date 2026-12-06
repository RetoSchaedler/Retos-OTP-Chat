Import("env")

files = [
    "dump.c",
    "lpc.c",
    "nlp.c",
    "postfilter.c",
    "sine.c",
    "codec2.c",
    "codec2_fft.c",
    "kiss_fft.c",
    "kiss_fftr.c",
    "interp.c",
    "lsp.c",
    "phase.c",
    "quantise.c",
    "pack.c",
    "codebook.c",
    "codebookd.c",
    "codebookjmv.c",
    "codebookge.c",
    "mbest.c",
    "newamp1.c",
    "codebooknewamp1.c",
    "codebooknewamp1_energy.c",
]
src_filter = " ".join("+<%s>" % name for name in files)
env.BuildSources(
    env.subst("$BUILD_DIR/codec2"),
    "third_party/codec2-src/src",
    src_filter,
)
