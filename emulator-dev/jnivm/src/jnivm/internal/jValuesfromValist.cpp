#include <jnivm/internal/jValuesfromValist.h>
#include <jnivm/internal/skipJNIType.h>
#include <cstring>
#include <string>
#include <stdexcept>
#include <algorithm>

#ifdef _WIN32
namespace {
// System V AMD64 va_list as produced by guest ELF code compiled with a
// Linux target: a pointer to __va_list_tag {gp_offset, fp_offset,
// overflow_arg_area, reg_save_area}. The host's Win64 va_list is a plain
// char*, so va_arg cannot consume it - walk the register save area
// manually. reg_save_area layout: rdi,rsi,rdx,rcx,r8,r9 (8 bytes each),
// then xmm0..xmm7 (16 bytes each). gp_offset starts at 8*<named GP args>
// and saturates at 48; fp_offset starts at 48+16*<named FP args> and
// saturates at 176; further arguments live in overflow_arg_area.
struct SysVVaTag {
    unsigned int gp_offset;
    unsigned int fp_offset;
    void* overflow_arg_area;
    void* reg_save_area;
};

static unsigned long long SysVGp(SysVVaTag* tag) {
    unsigned long long val;
    if (tag->gp_offset < 48) {
        val = *(unsigned long long*)((char*)tag->reg_save_area + tag->gp_offset);
        tag->gp_offset += 8;
    } else {
        val = *(unsigned long long*)tag->overflow_arg_area;
        tag->overflow_arg_area = (char*)tag->overflow_arg_area + 8;
    }
    return val;
}

static double SysVFp(SysVVaTag* tag) {
    double val;
    if (tag->fp_offset < 176) {
        val = *(double*)((char*)tag->reg_save_area + tag->fp_offset);
        tag->fp_offset += 16;
    } else {
        val = *(double*)tag->overflow_arg_area;
        tag->overflow_arg_area = (char*)tag->overflow_arg_area + 8;
    }
    return val;
}

// Shared signature walk. Args are consumed in signature order; GP and FP
// counters advance independently, so interleaved I/F/J sequences decode
// correctly.
static std::vector<jvalue> SysVWalk(SysVVaTag* tag, const char* signature) {
    const char* end = signature + strlen(signature);
    std::vector<jvalue> values;
    if (signature[0] != '(') {
        throw std::invalid_argument("Signature doesn't begin with '(' " + std::string(signature));
    }
    signature++;
    for (; *signature != ')' && signature != end; ++signature) {
        values.emplace_back();
        switch (*signature) {
        case 'V':
            // Void has size 0 ignore it
            break;
        case 'Z':
            // These are promoted to int
            values.back().z = (jboolean)SysVGp(tag);
            break;
        case 'B':
            values.back().b = (jbyte)SysVGp(tag);
            break;
        case 'S':
            values.back().s = (jshort)SysVGp(tag);
            break;
        case 'C':
            values.back().c = (jchar)SysVGp(tag);
            break;
        case 'I':
            values.back().i = (jint)SysVGp(tag);
            break;
        case 'J':
            values.back().j = (jlong)SysVGp(tag);
            break;
        case 'F':
            // Floats are promoted to double in a va_list
            values.back().f = (jfloat)SysVFp(tag);
            break;
        case 'D':
            values.back().d = SysVFp(tag);
            break;
        case '[':
            // Multi-dimensional array types span several signature chars
            // but are a single pointer argument.
            signature = jnivm::SkipJNIType(signature + 1, end) - 1;
            values.back().l = (jobject)SysVGp(tag);
            break;
        case 'L': {
            const char* semicolon = std::find(signature, end, ';');
            if (semicolon == end) {
                throw std::invalid_argument("Signature missing ';' after 'L'");
            }
            // Skip the class name.  Without this the walk keeps iterating
            // over "com/example/Class" one character per argument, so every
            // argument after an object parameter was read from the wrong
            // slot of the jvalue vector (and the vector grew by one entry
            // per character).  The host va_list walker below does the same
            // skip via `signature = std::find(signature, end, ';')`.
            signature = semicolon;
            values.back().l = (jobject)SysVGp(tag);
            break;
        }
        }
    }
    return values;
}
} // namespace

std::vector<jvalue> jnivm::SysVJValuesfromValist(void* tag, const char* signature) {
    return SysVWalk((SysVVaTag*)tag, signature);
}
#endif

std::vector<jvalue> jnivm::JValuesfromValist(va_list list, const char* signature) {
	auto org = signature;
	const char* end = signature + strlen(signature);
	std::vector<jvalue> values;
	if(signature[0] != '(') {
		throw std::invalid_argument("Signature doesn't begin with '(' " + std::string(signature));
	}
	signature++;
	for(size_t i = 0; *signature != ')' && signature != end; ++i) {
		values.emplace_back();
		switch (*signature) {
		case 'V':
				// Void has size 0 ignore it
				break;
		case 'Z':
				// These are promoted to int (gcc warning)
				values.back().z = (jboolean)va_arg(list, int);
				break;
		case 'B':
				// These are promoted to int (gcc warning)
				values.back().b = (jbyte)va_arg(list, int);
				break;
		case 'S':
				// These are promoted to int (gcc warning)
				values.back().s = (jshort)va_arg(list, int);
				break;
		case 'C':
				// These are promoted to int (gcc warning)
				values.back().c = (jchar)va_arg(list, int);
				break;
		case 'I':
				values.back().i = va_arg(list, jint);
				break;
		case 'J':
				values.back().j = va_arg(list, jlong);
				break;
		case 'F':
				values.back().f = (jfloat)va_arg(list, jdouble);
				break;
		case 'D':
				values.back().d = va_arg(list, jdouble);
				break;
		case '[':
				signature = jnivm::SkipJNIType(signature + 1, end) - 1;
				values.back().l = va_arg(list, jobject);
				break;
		case 'L':
				signature = std::find(signature, end, ';');
				if(signature == end) {
					throw std::invalid_argument("Signature missing ';' after 'L'");
				}
				values.back().l = va_arg(list, jobject);
				break;
		}
		signature++;
	}
	return values;
}
