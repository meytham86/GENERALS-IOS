// GeneralsX @bugfix 26/12/2026 Haptic taps for the touch controls.
//
// Must not see the Windows compatibility headers (built without the precompiled
// header): they define BOOL as int, the Objective-C runtime defines it as bool.

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE

#include <objc/message.h>
#include <objc/runtime.h>

// style is a UIImpactFeedbackStyle: 0 light, 1 medium, 2 heavy.
void triggerHapticFeedback(int style)
{
	Class generatorClass = objc_getClass("UIImpactFeedbackGenerator");
	if (generatorClass == nullptr)
		return;

	using AllocFn = id (*)(Class, SEL);
	using InitFn = id (*)(id, SEL, long);
	using VoidFn = void (*)(id, SEL);

	id generator = reinterpret_cast<AllocFn>(objc_msgSend)(generatorClass, sel_registerName("alloc"));
	generator = reinterpret_cast<InitFn>(objc_msgSend)(generator, sel_registerName("initWithStyle:"), static_cast<long>(style));
	if (generator == nullptr)
		return;

	reinterpret_cast<VoidFn>(objc_msgSend)(generator, sel_registerName("impactOccurred"));
	reinterpret_cast<VoidFn>(objc_msgSend)(generator, sel_registerName("release"));
}

#endif
