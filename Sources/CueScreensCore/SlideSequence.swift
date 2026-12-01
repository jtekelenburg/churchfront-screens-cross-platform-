import CueScreensSlideCore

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

    public static func canRemove(count: Int, at index: Int) -> Bool {
        cs_plan_slide_removal(count, index, -1, true, false).allowed
    }
}
