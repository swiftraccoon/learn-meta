# Custom build rules for learn-meta project
# This file contains custom Buck2 build rules and macros

# Helper function for creating test targets
def create_test_target(name, srcs, deps = []):
    """
    Creates a standardized test target.

    Args:
        name: The name of the test target
        srcs: Source files for the test
        deps: Dependencies for the test
    """
    native.cxx_test(
        name = name,
        srcs = srcs,
        deps = deps + ["//third-party:gtest"],
    )

# Helper for creating library targets with Meta's conventions
def meta_cxx_library(name, srcs = [], headers = [], deps = [], **kwargs):
    """
    Creates a C++ library following Meta's conventions.

    Args:
        name: The name of the library
        srcs: Source files
        headers: Header files
        deps: Dependencies
        **kwargs: Additional arguments passed to cxx_library
    """
    native.cxx_library(
        name = name,
        srcs = srcs,
        headers = headers,
        deps = deps,
        compiler_flags = [
            "-std=c++20",
            "-Wall",
            "-Wextra",
        ],
        **kwargs
    )