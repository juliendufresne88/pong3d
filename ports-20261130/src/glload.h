/* Chargeur OpenGL 3.3 minimal (via SDL_GL_GetProcAddress). Pong 3D, port portable. */
#ifndef PG_GLLOAD_H
#define PG_GLLOAD_H
#include <SDL.h>
#include <SDL_opengl.h>

#define PG_GL_FUNCS \
 X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLSHADERSOURCEPROC, glShaderSource) \
 X(PFNGLCOMPILESHADERPROC, glCompileShader) X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
 X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
 X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
 X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
 X(PFNGLUSEPROGRAMPROC, glUseProgram) X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
 X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv) X(PFNGLUNIFORM3FVPROC, glUniform3fv) \
 X(PFNGLUNIFORM1FPROC, glUniform1f) X(PFNGLUNIFORM1IPROC, glUniform1i) X(PFNGLUNIFORM2FPROC, glUniform2f) \
 X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) \
 X(PFNGLGENBUFFERSPROC, glGenBuffers) X(PFNGLBINDBUFFERPROC, glBindBuffer) \
 X(PFNGLBUFFERDATAPROC, glBufferData) X(PFNGLBUFFERSUBDATAPROC, glBufferSubData) \
 X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
 X(PFNGLVERTEXATTRIBDIVISORPROC, glVertexAttribDivisor) X(PFNGLDRAWARRAYSINSTANCEDPROC, glDrawArraysInstanced) \
 X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
 X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
 X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) \
 X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer) \
 X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) \
 X(PFNGLACTIVETEXTUREPROC, glActiveTexture)

#define X(t, n) extern t p_##n;
PG_GL_FUNCS
#undef X

/* Fonctions GL 1.1 chargées aussi dynamiquement : aucune liaison à libGL / opengl32 requise. */
#define PG_GL11_FUNCS \
 Y(void, glBindTexture, (GLenum a, GLuint b)) Y(void, glPixelStorei, (GLenum a, GLint b)) \
 Y(void, glTexSubImage2D, (GLenum a, GLint b, GLint c, GLint d, GLsizei e, GLsizei f, GLenum g, GLenum h, const void *i)) \
 Y(void, glTexImage2D, (GLenum a, GLint b, GLint c, GLsizei d, GLsizei e, GLint f, GLenum g, GLenum h, const void *i)) \
 Y(void, glTexParameteri, (GLenum a, GLenum b, GLint c)) Y(void, glGenTextures, (GLsizei a, GLuint *b)) \
 Y(void, glDisable, (GLenum a)) Y(void, glEnable, (GLenum a)) Y(void, glDrawArrays, (GLenum a, GLint b, GLsizei c)) \
 Y(void, glDepthMask, (GLboolean a)) Y(void, glCullFace, (GLenum a)) Y(void, glFrontFace, (GLenum a)) \
 Y(void, glBlendFunc, (GLenum a, GLenum b)) Y(const GLubyte *, glGetString, (GLenum a)) \
 Y(void, glViewport, (GLint a, GLint b, GLsizei c, GLsizei d)) Y(void, glClearColor, (GLfloat a, GLfloat b, GLfloat c, GLfloat d)) \
 Y(void, glClear, (GLbitfield a)) Y(void, glFinish, (void)) \
 Y(void, glReadPixels, (GLint a, GLint b, GLsizei c, GLsizei d, GLenum e, GLenum f, void *g))

#define Y(r, n, args) typedef r (APIENTRY *PGPFN_##n) args; extern PGPFN_##n p_##n;
PG_GL11_FUNCS
#undef Y
int pg_gl_load(void); /* 1 si tout est chargé */
#endif
