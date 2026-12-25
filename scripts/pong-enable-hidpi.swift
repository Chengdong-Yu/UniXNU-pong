#!/usr/bin/swift
import CoreGraphics
import Foundation

func fail(_ message: String) -> Never {
    FileHandle.standardError.write(Data((message + "\n").utf8))
    exit(EXIT_FAILURE)
}

func isPanelMode(_ mode: CGDisplayMode) -> Bool {
    (mode.pixelWidth == 2412 && mode.pixelHeight == 1080) ||
        (mode.pixelWidth == 1080 && mode.pixelHeight == 2412)
}

func isHiDPI(_ mode: CGDisplayMode) -> Bool {
    isPanelMode(mode) && mode.pixelWidth / 2 == mode.width &&
        mode.pixelHeight / 2 == mode.height
}

let display = CGMainDisplayID()
let options = [kCGDisplayShowDuplicateLowResolutionModes as String: true] as CFDictionary
let modes = CGDisplayCopyAllDisplayModes(display, options) as? [CGDisplayMode] ?? []
if CommandLine.arguments.dropFirst().elementsEqual(["--list"]) {
    let size = CGDisplayScreenSize(display)
    print("Built-in: \(CGDisplayIsBuiltin(display) != 0), physical size \(size.width)×\(size.height) mm")
    let activeID = CGDisplayCopyDisplayMode(display)?.ioDisplayModeID
    for mode in modes {
        let active = mode.ioDisplayModeID == activeID ? " [active]" : ""
        print("\(mode.width)×\(mode.height) points, \(mode.pixelWidth)×\(mode.pixelHeight) pixels, \(mode.refreshRate) Hz\(active)")
    }
    exit(EXIT_SUCCESS)
}
guard CGDisplayIsBuiltin(display) != 0,
      let current = CGDisplayCopyDisplayMode(display),
      isPanelMode(current) else {
    fail("The current WindowServer session does not expose the built-in Pong panel.")
}
if isHiDPI(current) {
    print("HiDPI \(current.width)×\(current.height) at 2× is active.")
    exit(EXIT_SUCCESS)
}

guard let selected = modes.first(where: {
    isHiDPI($0) && $0.pixelWidth == current.pixelWidth && $0.pixelHeight == current.pixelHeight &&
        abs($0.refreshRate - current.refreshRate) < 0.1
}) else {
    fail("WindowServer has not offered a 2× mode at the current panel refresh rate.")
}

var configuration: CGDisplayConfigRef?
guard CGBeginDisplayConfiguration(&configuration) == .success, let configuration else {
    fail("Could not start a Quartz display configuration.")
}
let configured = CGConfigureDisplayWithDisplayMode(configuration, display, selected, nil)
guard configured == .success else {
    CGCancelDisplayConfiguration(configuration)
    fail("Quartz rejected the HiDPI mode (\(configured.rawValue)).")
}
let committed = CGCompleteDisplayConfiguration(configuration, .permanently)
guard committed == .success,
      let active = CGDisplayCopyDisplayMode(display),
      isHiDPI(active) else {
    fail("Quartz did not confirm that HiDPI became active.")
}
print("HiDPI \(active.width)×\(active.height) at 2× is active.")
