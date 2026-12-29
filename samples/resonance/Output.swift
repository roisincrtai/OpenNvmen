import CoreAudio
import Foundation

struct Output: Equatable {
    var device: AudioObjectID = 0
    var name = ""
    var headphones = false
    var builtIn = false
    var latency = 0.0

    private static func read<T>(_ object: AudioObjectID, _ selector: AudioObjectPropertySelector, _ scope: AudioObjectPropertyScope, _ start: T) -> T? {
        var address = AudioObjectPropertyAddress(mSelector: selector, mScope: scope, mElement: kAudioObjectPropertyElementMain)
        guard AudioObjectHasProperty(object, &address) else { return nil }
        var value = start
        var size = UInt32(MemoryLayout<T>.size)
        let status = withUnsafeMutablePointer(to: &value) { AudioObjectGetPropertyData(object, &address, 0, nil, &size, $0) }
        return status == noErr ? value : nil
    }

    static func current() -> Output {
        var out = Output()
        let system = AudioObjectID(kAudioObjectSystemObject)
        guard let device = read(system, kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, AudioObjectID(0)), device != 0 else { return out }
        out.device = device
        if let name = read(device, kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, Unmanaged<CFString>?.none), let name { out.name = name.takeRetainedValue() as String }
        let transport = read(device, kAudioDevicePropertyTransportType, kAudioObjectPropertyScopeGlobal, UInt32(0)) ?? 0
        let source = read(device, kAudioDevicePropertyDataSource, kAudioDevicePropertyScopeOutput, UInt32(0)) ?? 0
        let words = out.name.lowercased()
        let worn = ["head", "ear", "pod", "bud"].contains { words.contains($0) }
        let wireless = transport == kAudioDeviceTransportTypeBluetooth || transport == kAudioDeviceTransportTypeBluetoothLE
        let loud = ["speaker", "soundbar", "boom", "home"].contains { words.contains($0) }
        out.headphones = source == 0x6864_706e || (worn && !loud) || (wireless && !loud)
        out.builtIn = transport == kAudioDeviceTransportTypeBuiltIn && !out.headphones
        let rate = read(device, kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, Float64(48000)) ?? 48000
        let scope = kAudioDevicePropertyScopeOutput
        let frames = [kAudioDevicePropertyLatency, kAudioDevicePropertySafetyOffset, kAudioDevicePropertyBufferFrameSize].reduce(UInt32(0)) {
            $0 + (read(device, $1, scope, UInt32(0)) ?? 0)
        }
        out.latency = min(Double(frames) / max(rate, 8000), 0.5)
        return out
    }
}
