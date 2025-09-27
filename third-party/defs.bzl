# Helper functions for third-party dependencies

def homebrew_library(
    name,
    brew,
    homebrew_header_path = "include",
    exported_preprocessor_flags = [],
    exported_linker_flags = [],
    deps = [],
    visibility = ["PUBLIC"]):

    # For now, use hardcoded Homebrew paths for macOS
    # TODO: Make this more portable
    # Add version-specific paths for libraries installed in Cellar
    include_flags = ["-I/opt/homebrew/include"]

    # Special handling for libpqxx which is version-specific
    if brew == "libpqxx":
        include_flags.append("-I/opt/homebrew/Cellar/libpqxx/7.10.1/include")

    native.prebuilt_cxx_library(
        name = name,
        exported_preprocessor_flags = exported_preprocessor_flags + include_flags,
        exported_linker_flags = exported_linker_flags + [
            "-L/opt/homebrew/lib",
        ],
        deps = deps,
        visibility = visibility,
    )