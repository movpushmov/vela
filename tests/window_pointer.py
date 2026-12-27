"""Test the patched driver's pointer policy with no Wine process, input or real UI."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def check(driver):
    application = (driver / "cocoa_app.m").read_text()
    clipping = (driver / "cocoa_cursorclipping.m").read_text()
    # Exercise the same predicate that ships, not a second implementation.
    match = re.search(r"^BOOL velaPointerAllowed\(void\)\n\{.*?^\}", application, re.M | re.S)
    assert match
    predicate = match.group()
    for selector, action in [
        ("setCursorPosition:(CGPoint)pos", "return YES;"),
        ("startClippingCursor:(CGRect)rect", "return YES;"),
        ("updateCursor:(BOOL)force", "return;"),
        ("reassertCursorSoon", "return;"),
    ]:
        assert f"{selector}\n    {{\n        if (!velaPointerAllowed()) {action}" in application
    assert "if (!window || velaPointerAllowed())" in application
    assert "if (!clippingCursor || !velaPointerAllowed())" in clipping
    assert "from:(const CGPoint*)currentLocation\n    {\n        if (!velaPointerAllowed()) return TRUE;" in clipping
    for body in (application, clipping):
        code = re.sub(r"/\*.*?\*/|//[^\n]*", "", body, flags=re.S)
        assert code.count("CGWarpMouseCursorPosition(") == 1
    # The mock has no AppKit dependency. Neither the cursor nor the current
    # key application is touched, even in the positive test case.
    source = r"""
#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#include <assert.h>
@interface WineWindow : NSObject
@end
@implementation WineWindow
@end
@interface MockApp : NSObject
@property BOOL isActive;
@property (strong) id keyWindow;
@end
@implementation MockApp
@end
static MockApp *NSApp;
static BOOL inactive;
static BOOL vela_inactive(void) { return inactive; }
""" + predicate + r"""
int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 2);
        NSApp = [MockApp new];
        BOOL preview = !strcmp(argv[1], "preview");
        for (int active = 0; active <= 1; ++active)
        for (int background = 0; background <= 1; ++background)
        for (int key = 0; key <= 2; ++key) {
            NSApp.isActive = active;
            inactive = background;
            NSApp.keyWindow = key == 2 ? [WineWindow new] : (key ? [NSObject new] : nil);
            assert(velaPointerAllowed() == (!preview && active && !background && key == 2));
        }
    }
    return 0;
}
"""
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory)
        obj = path / "policy.m"
        obj.write_text(source)
        binary = path / "policy"
        subprocess.run(["xcrun", "clang", "-Werror", "-fblocks", "-fobjc-arc",
                        "-framework", "Foundation", obj, "-o", binary], check=True)
        for mode in ["preview", "keep", "unset"]:
            env = os.environ.copy()
            env.pop("VELA_TEXTURE_FOCUS", None)
            if mode != "unset":
                env["VELA_TEXTURE_FOCUS"] = mode
            subprocess.run([binary, mode], env=env, check=True, timeout=12)


if __name__ == "__main__":
    check(Path(sys.argv[1]))
    print("Pointer ownership and focus transitions verified in 36 simulated states.")
