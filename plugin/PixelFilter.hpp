// One texture lookup per screen pixel, using the editor's existing compatibility OpenGL context.
#pragma once
#include "OpenGL.hpp"
#ifdef DISTRHO_OS_WINDOWS
# include <windows.h>
#endif

namespace probe { namespace gui {

class PixelFilter {
public:
    ~PixelFilter() { if (program) glDeleteProgram(program); }

    // Compile once per editor, only when the user first needs fractional scaling.
    bool available()
    {
        if (tried) return program != 0;
        tried = true;
        const GLubyte* version = glGetString(GL_VERSION);
        if (!version || version[0] < '2') return false;
#ifdef DISTRHO_OS_WINDOWS
        if (!loadFunctions()) return false;
#endif
        // The nearest texel boundary is at an integer coordinate. More than half a
        // screen pixel from it the sample is pure. Inside that strip the two weights
        // are the visible areas on each side. GL_LINEAR combines both axes at once.
        static const char* const source = R"GLSL(#version 110
            uniform sampler2D panel;
            uniform vec3 textureAndZoom;
            void main() {
                vec2 size = textureAndZoom.xy;
                vec2 p = gl_TexCoord[0].xy * size;
                vec2 edge = floor(p + 0.5);
                vec2 offset = clamp((p - edge) * textureAndZoom.z, -0.5, 0.5);
                gl_FragColor = texture2D(panel, (edge + offset) / size);
            }
        )GLSL";
        const GLuint shader = glCreateShader(GL_FRAGMENT_SHADER);
        if (!shader) return false;
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        const GLuint candidate = ok ? glCreateProgram() : 0;
        if (candidate) {
            glAttachShader(candidate, shader);
            glLinkProgram(candidate);
        }
        glDeleteShader(shader);
        if (!candidate) return false;
        glGetProgramiv(candidate, GL_LINK_STATUS, &ok);
        location = ok ? glGetUniformLocation(candidate, "textureAndZoom") : -1;
        if (location < 0) { glDeleteProgram(candidate); return false; }
        program = candidate;
        return true;
    }

    void begin(int width, int height, double zoom)
    {
        glGetIntegerv(GL_CURRENT_PROGRAM, &previous);
        glUseProgram(program);
        glUniform3f(location, (GLfloat)width, (GLfloat)height, (GLfloat)zoom);
    }
    void end() { glUseProgram((GLuint)previous); }

private:
    bool tried = false;
    GLuint program = 0;
    GLint location = -1, previous = 0;

#ifdef DISTRHO_OS_WINDOWS
    // Windows exports only OpenGL 1.1 directly. Resolve the optional calls in this context.
    template<class T> static bool load(T& fn, const char* name)
    {
        const auto addr = reinterpret_cast<intptr_t>(wglGetProcAddress(name));
        if (addr == -1 || (addr >= 0 && addr <= 3)) return false;
        fn = reinterpret_cast<T>(addr);
        return true;
    }
# define PROBE_GL_CALLS(X) \
    X(CREATESHADER, CreateShader) X(SHADERSOURCE, ShaderSource) X(COMPILESHADER, CompileShader) \
    X(GETSHADERIV, GetShaderiv) X(CREATEPROGRAM, CreateProgram) X(ATTACHSHADER, AttachShader) \
    X(LINKPROGRAM, LinkProgram) X(DELETESHADER, DeleteShader) X(GETPROGRAMIV, GetProgramiv) \
    X(GETUNIFORMLOCATION, GetUniformLocation) X(DELETEPROGRAM, DeleteProgram) \
    X(USEPROGRAM, UseProgram) X(UNIFORM3F, Uniform3f)
# define PROBE_DECLARE(type, name) PFNGL##type##PROC gl##name = nullptr;
    PROBE_GL_CALLS(PROBE_DECLARE)
# undef PROBE_DECLARE
    bool loadFunctions()
    {
# define PROBE_LOAD(type, name) if (!load(gl##name, "gl" #name)) return false;
        PROBE_GL_CALLS(PROBE_LOAD)
# undef PROBE_LOAD
        return true;
    }
# undef PROBE_GL_CALLS
#endif
};

}} // namespace probe::gui
