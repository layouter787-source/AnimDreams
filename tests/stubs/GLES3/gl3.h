#pragma once
#include <cstddef>
typedef unsigned int GLuint; typedef int GLint; typedef unsigned int GLenum; typedef int GLsizei; typedef ptrdiff_t GLsizeiptr;
typedef unsigned char GLboolean; typedef float GLfloat; typedef char GLchar; typedef unsigned int GLbitfield;
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_ARRAY_BUFFER 0x8892
#define GL_STATIC_DRAW 0x88E4
#define GL_STREAM_DRAW 0x88E0
#define GL_FLOAT 0x1406
#define GL_FALSE 0
#define GL_BLEND 0x0BE2
#define GL_DST_COLOR 0x0306
#define GL_ONE 1
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_ONE_MINUS_SRC_COLOR 0x0301
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_RGBA8 0x8058
#define GL_RGBA 0x1908
#define GL_UNSIGNED_BYTE 0x1401
#define GL_TEXTURE0 0x84C0
#define GL_TRIANGLE_STRIP 5
#define GL_TRIANGLES 4
#define GL_COLOR_BUFFER_BIT 0x4000
GLuint glCreateShader(GLenum); void glShaderSource(GLuint, GLsizei, const GLchar* const*, const GLint*); void glCompileShader(GLuint);
void glGetShaderiv(GLuint, GLenum, GLint*); void glGetShaderInfoLog(GLuint, GLsizei, GLsizei*, GLchar*);
GLuint glCreateProgram(); void glAttachShader(GLuint, GLuint); void glLinkProgram(GLuint); void glDeleteShader(GLuint);
GLint glGetUniformLocation(GLuint, const GLchar*);
void glGenVertexArrays(GLsizei, GLuint*); void glBindVertexArray(GLuint); void glGenBuffers(GLsizei, GLuint*); void glBindBuffer(GLenum, GLuint);
void glBufferData(GLenum, GLsizeiptr, const void*, GLenum); void glEnableVertexAttribArray(GLuint);
void glVertexAttribPointer(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
void glEnable(GLenum); void glBlendFunc(GLenum, GLenum); void glGenTextures(GLsizei, GLuint*); void glBindTexture(GLenum, GLuint);
void glTexParameteri(GLenum, GLenum, GLint);
void glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
void glTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*);
void glUseProgram(GLuint); void glActiveTexture(GLenum); void glUniform1i(GLint, GLint); void glUniform1f(GLint, GLfloat);
void glUniform2f(GLint, GLfloat, GLfloat); void glUniform3f(GLint, GLfloat, GLfloat, GLfloat); void glUniform4f(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
void glDrawArrays(GLenum, GLint, GLsizei); void glViewport(GLint, GLint, GLsizei, GLsizei); void glClearColor(GLfloat, GLfloat, GLfloat, GLfloat);
void glClear(GLbitfield); void glDeleteTextures(GLsizei, const GLuint*);
