import CueScreensSlideCore
import Foundation

public enum SlideSequence {
    public static func firstEnabled(count: Int, from index: Int, step: Int,
                                    isEnabled: @escaping (Int) -> Bool) -> Int? {
        let found = withUnsafePointer(to: isEnabled) { predicate in
            cs_first_enabled_slide(count, index, step, UnsafeRawPointer(predicate)) { context, offset in
                context?.assumingMemoryBound(to: ((Int) -> Bool).self).pointee(offset) ?? false
            }
        }
        return found < 0 ? nil : found
    }

    public static func arrangedGroupIndices(groups: [UUID], requests: [UUID]) -> [Int] {
        func keys(_ ids: [UUID]) -> ([UInt8], [CSGroupKey]) {
            var bytes: [UInt8] = []
            bytes.reserveCapacity(ids.count * 16)
            var entries: [CSGroupKey] = []
            entries.reserveCapacity(ids.count)
            for id in ids {
                entries.append(CSGroupKey(start: bytes.count, length: 16))
                withUnsafeBytes(of: id.uuid) { bytes.append(contentsOf: $0) }
            }
            return (bytes, entries)
        }

        let (groupBytes, groupKeys) = keys(groups)
        let (requestBytes, requestKeys) = keys(requests)
        var result = Array(repeating: 0, count: requests.count)
        let count = groupBytes.withUnsafeBufferPointer { source in
            groupKeys.withUnsafeBufferPointer { available in
                requestBytes.withUnsafeBufferPointer { requested in
                    requestKeys.withUnsafeBufferPointer { order in
                        result.withUnsafeMutableBufferPointer { output in
                            cs_arranged_group_order(source.baseAddress, available.baseAddress, available.count,
                                                    requested.baseAddress, order.baseAddress, order.count,
                                                    output.baseAddress)
                        }
                    }
                }
            }
        }
        result.removeLast(result.count - count)
        return result
    }

    public static func canRemove(count: Int, at index: Int) -> Bool {
        cs_plan_slide_removal(count, index, -1, true, false).allowed
    }
}
