#pragma once
// Operações de edição sobre o modelo (timeline e Flipbook), seguindo as regras do manual.
#include "model.hpp"

namespace pd {

Track* findTrack(Movie& m, Id id);
Content* findContent(Movie& m, Id id, Track** owner = nullptr);

Id addTrack(Movie& m, int index = -1);
Id addFlipbook(Movie& m, Id trackId, int start, int dur = 0);
Id addDrawing(Movie& m, Id trackId, int start, int dur = 0);
bool deleteContent(Movie& m, Id id);
Id duplicateContent(Movie& m, Id id);
bool moveContent(Movie& m, Id id, int newStart, Id newTrackId);
bool trimContent(Movie& m, Id id, int newStart, int newDur);
Id splitContent(Movie& m, Id id, int atFrame);
Content cloneContent(Movie& m, const Content& c);          // novo id + artes copiadas
Id placeContent(Movie& m, Id trackId, Content c);          // 0 se houver sobreposição  // devolve o novo content (parte direita)

// ---- Flipbook (t = tempo local do content) ----
Frame* frameAt(FlipTrack& tr, int t);
const Frame* frameAt(const FlipTrack& tr, int t);
Id ensureFrameAt(Movie& m, Content& c, int ft, int t);  // cria quadro em branco (dur 1) se a célula está vazia
int addFrame(Movie& m, Content& c, int ft, int t);       // devolve o novo tempo
int duplicateFrame(Movie& m, Content& c, int ft, int t);
int insertFrameAt(Movie& m, Content& c, int ft, int t, Id art);
bool deleteFrame(Content& c, int ft, int t);
bool clearFrame(Movie& m, Content& c, int ft, int t);    // troca por arte vazia (desfazível)
bool splitFrame(Movie& m, Content& c, int ft, int t);
bool fillDuration(Content& c, int ft, int t);
bool setFrameDuration(Content& c, int ft, int t, int dur);
bool flipFrames(Content& c, int ft, int t0, int t1);
int addFlipTrack(Content& c);

}  // namespace pd
