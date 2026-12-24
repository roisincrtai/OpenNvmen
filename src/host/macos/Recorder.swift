import AVFoundation
import CoreVideo
import Foundation
import Metal
import MetalPerformanceShaders
import QuartzCore

public struct SoundTap {
    public var rate: Int
    public var latency: () -> Double
    public var begin: () -> Void
    public var end: () -> Void
    public var read: (UnsafeMutablePointer<Float>, Int) -> Int
    public var age: () -> Double

    public init(rate: Int, latency: @escaping () -> Double, begin: @escaping () -> Void, end: @escaping () -> Void,
                read: @escaping (UnsafeMutablePointer<Float>, Int) -> Int, age: @escaping () -> Double) {
        self.rate = rate
        self.latency = latency
        self.begin = begin
        self.end = end
        self.read = read
        self.age = age
    }
}

final class Recorder {
    let url: URL
    let width: Int
    let height: Int
    private let rate: Int
    private let writer: AVAssetWriter
    private let video: AVAssetWriterInput
    private let adaptor: AVAssetWriterInputPixelBufferAdaptor
    private var audio: AVAssetWriterInput?
    private let sound: SoundTap?
    private let queue = DispatchQueue(label: "org.opennumen.recorder", qos: .userInitiated)
    private var timer: DispatchSourceTimer?
    private let began = CACurrentMediaTime()
    private var cache: CVMetalTextureCache?
    private var scaler: MPSImageBilinearScale?
    private var lastFrame = -1
    private var format: CMAudioFormatDescription?
    private var soundStart: Double?
    private var soundFrames: Int64 = 0
    private var samples = [Float](repeating: 0, count: 4096 * 2)
    private let lock = NSLock()
    private var written = 0
    private var dropped = 0
    private var finished = false
    private let pending = DispatchGroup()

    init(url: URL, width: Int, height: Int, rate: Int, sound: SoundTap?) throws {
        self.url = url
        self.width = width & ~1
        self.height = height & ~1
        self.rate = rate
        self.sound = sound
        writer = try AVAssetWriter(outputURL: url, fileType: .mp4)
        writer.movieFragmentInterval = CMTime(value: 5, timescale: 1)
        let bits = Int(Double(self.width * self.height * rate) * 0.1)
        video = AVAssetWriterInput(mediaType: .video, outputSettings: [
            AVVideoCodecKey: AVVideoCodecType.hevc,
            AVVideoWidthKey: self.width,
            AVVideoHeightKey: self.height,
            AVVideoColorPropertiesKey: [
                AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2,
                AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2,
                AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2,
            ],
            AVVideoCompressionPropertiesKey: [
                AVVideoAverageBitRateKey: bits,
                AVVideoExpectedSourceFrameRateKey: rate,
                AVVideoMaxKeyFrameIntervalDurationKey: 2,
            ],
        ])
        video.expectsMediaDataInRealTime = true
        adaptor = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: video, sourcePixelBufferAttributes: [
            kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA,
            kCVPixelBufferWidthKey as String: self.width,
            kCVPixelBufferHeightKey as String: self.height,
            kCVPixelBufferMetalCompatibilityKey as String: true,
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any](),
        ])
        writer.add(video)
        if let sound {
            let input = AVAssetWriterInput(mediaType: .audio, outputSettings: [
                AVFormatIDKey: kAudioFormatMPEG4AAC,
                AVSampleRateKey: sound.rate,
                AVNumberOfChannelsKey: 2,
                AVEncoderBitRateKey: 320_000,
            ])
            input.expectsMediaDataInRealTime = true
            writer.add(input)
            audio = input
            var description = AudioStreamBasicDescription(mSampleRate: Float64(sound.rate), mFormatID: kAudioFormatLinearPCM,
                                                          mFormatFlags: kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, mBytesPerPacket: 8,
                                                          mFramesPerPacket: 1, mBytesPerFrame: 8, mChannelsPerFrame: 2, mBitsPerChannel: 32, mReserved: 0)
            CMAudioFormatDescriptionCreate(allocator: nil, asbd: &description, layoutSize: 0, layout: nil, magicCookieSize: 0, magicCookie: nil,
                                           extensions: nil, formatDescriptionOut: &format)
        }
        guard writer.startWriting() else { throw writer.error ?? CocoaError(.fileWriteUnknown) }
        writer.startSession(atSourceTime: .zero)
        guard sound != nil else { return }
        sound?.begin()
        let timer = DispatchSource.makeTimerSource(queue: queue)
        timer.schedule(deadline: .now() + 0.05, repeating: 0.05)
        timer.setEventHandler { [weak self] in self?.pull() }
        timer.resume()
        self.timer = timer
    }

    var seconds: Double { CACurrentMediaTime() - began }

    var counts: (written: Int, dropped: Int) {
        lock.lock()
        defer { lock.unlock() }
        return (written, dropped)
    }

    private func missed() {
        lock.lock()
        dropped += 1
        lock.unlock()
    }

    func take(_ picture: MTLTexture, on commands: MTLCommandBuffer) {
        guard !finished else { return }
        let frame = Int((seconds * Double(rate)).rounded())
        guard frame > lastFrame else { return }
        if cache == nil {
            let attributes = [kCVMetalTextureUsage as String: NSNumber(value: MTLTextureUsage([.shaderRead, .shaderWrite]).rawValue)] as CFDictionary
            CVMetalTextureCacheCreate(nil, nil, commands.device, attributes, &cache)
        }
        var buffer: CVPixelBuffer?
        var wrapped: CVMetalTexture?
        guard let cache, let pool = adaptor.pixelBufferPool, CVPixelBufferPoolCreatePixelBuffer(nil, pool, &buffer) == kCVReturnSuccess, let buffer,
              CVMetalTextureCacheCreateTextureFromImage(nil, cache, buffer, nil, .bgra8Unorm, width, height, 0, &wrapped) == kCVReturnSuccess,
              let wrapped, let target = CVMetalTextureGetTexture(wrapped) else { return missed() }
        lastFrame = frame
        if picture.width & ~1 == width, picture.height & ~1 == height {
            guard let blit = commands.makeBlitCommandEncoder() else { return missed() }
            blit.copy(from: picture, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(x: 0, y: 0, z: 0),
                      sourceSize: MTLSize(width: width, height: height, depth: 1), to: target, destinationSlice: 0, destinationLevel: 0,
                      destinationOrigin: MTLOrigin(x: 0, y: 0, z: 0))
            blit.endEncoding()
        } else {
            if scaler == nil { scaler = MPSImageBilinearScale(device: commands.device) }
            scaler?.encode(commandBuffer: commands, sourceTexture: picture, destinationTexture: target)
        }
        pending.enter()
        commands.addCompletedHandler { [self] _ in
            _ = wrapped
            queue.async { [self] in
                defer { pending.leave() }
                let time = CMTime(value: CMTimeValue(frame), timescale: CMTimeScale(rate))
                guard video.isReadyForMoreMediaData, adaptor.append(buffer, withPresentationTime: time) else { return missed() }
                lock.lock()
                written += 1
                lock.unlock()
            }
        }
    }

    private func pull() {
        guard let sound, let audio, let format else { return }
        while audio.isReadyForMoreMediaData {
            let count = samples.withUnsafeMutableBufferPointer { sound.read($0.baseAddress!, 4096) }
            guard count > 0 else { return }
            if soundStart == nil { soundStart = max(CACurrentMediaTime() - sound.age() + sound.latency() - began, 0) }
            let bytes = count * 8
            var block: CMBlockBuffer?
            guard CMBlockBufferCreateWithMemoryBlock(allocator: nil, memoryBlock: nil, blockLength: bytes, blockAllocator: nil, customBlockSource: nil,
                                                     offsetToData: 0, dataLength: bytes, flags: kCMBlockBufferAssureMemoryNowFlag, blockBufferOut: &block) == noErr,
                  let block else { return }
            samples.withUnsafeBytes { _ = CMBlockBufferReplaceDataBytes(with: $0.baseAddress!, blockBuffer: block, offsetIntoDestination: 0, dataLength: bytes) }
            let start = CMTimeAdd(CMTime(seconds: soundStart ?? 0, preferredTimescale: CMTimeScale(sound.rate)), CMTime(value: soundFrames, timescale: CMTimeScale(sound.rate)))
            var sample: CMSampleBuffer?
            CMAudioSampleBufferCreateReadyWithPacketDescriptions(allocator: nil, dataBuffer: block, formatDescription: format, sampleCount: count,
                                                                 presentationTimeStamp: start, packetDescriptions: nil, sampleBufferOut: &sample)
            soundFrames += Int64(count)
            if let sample { audio.append(sample) }
        }
    }

    func finish(_ done: @escaping (Bool) -> Void) {
        guard !finished else { return done(false) }
        finished = true
        pending.notify(queue: queue) { [self] in
            timer?.cancel()
            pull()
            sound?.end()
            video.markAsFinished()
            audio?.markAsFinished()
            writer.finishWriting { [self] in done(writer.status == .completed) }
        }
    }
}
