#include "tracker.h"

#include <string.h>

namespace hud {
namespace {

// A comemoração dura pouco; depois a sessão volta a ficar parada.
constexpr uint32_t kDoneMs = 20 * 1000;
// Com tudo parado há este tempo, o boneco dorme.
constexpr uint32_t kSleepMs = 5 * 60 * 1000;
// Sessão sem nenhum evento há este tempo é dada como morta (PC suspenso,
// processo encerrado sem avisar).
constexpr uint32_t kStaleMs = 30 * 60 * 1000;

int priority(State s) {
  switch (s) {
    case State::Waiting:
      return 4;
    case State::Working:
      return 3;
    case State::Thinking:
      return 2;
    case State::Done:
      return 1;
    default:
      return 0;
  }
}

// Copia a próxima palavra de *p para out e avança *p. Devolve false no fim.
bool word(const char** p, char* out, size_t size) {
  const char* s = *p;
  while (*s == ' ' || *s == '\t') s++;
  size_t n = 0;
  while (*s && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') {
    if (n + 1 < size) out[n++] = *s;
    s++;
  }
  out[n] = '\0';
  *p = s;
  return n > 0;
}

// Copia o resto da linha, sem cortar um caractere UTF-8 pelo meio.
void copy_text(char* out, size_t size, const char* s) {
  size_t n = 0;
  while (*s && *s != '\r' && *s != '\n' && n + 1 < size) out[n++] = *s++;
  while (n > 0 && out[n - 1] == ' ') n--;

  size_t tail = 0;
  while (tail < 3 && tail < n && (out[n - 1 - tail] & 0xC0) == 0x80) tail++;
  if (tail < n) {
    const uint8_t lead = static_cast<uint8_t>(out[n - 1 - tail]);
    const size_t need = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
    if (tail < need) n -= tail + 1;
  }
  out[n] = '\0';
}

bool number(const char* s, uint32_t* out) {
  if (!*s) return false;
  uint32_t n = 0;
  for (; *s; s++) {
    if (*s < '0' || *s > '9' || n > 100000000) return false;
    n = n * 10 + static_cast<uint32_t>(*s - '0');
  }
  *out = n;
  return true;
}

bool percent(const char* s, uint8_t* out) {
  uint32_t n;
  if (!number(s, &n) || n > 100) return false;
  *out = static_cast<uint8_t>(n);
  return true;
}

// O que vem depois do id em uma linha de evento.
struct Extras {
  bool has_project = false;
  char project[20];
  bool has_text = false;
  char text[128];
  bool has_context = false;
  uint8_t context;
  bool has_cents = false;
  uint32_t cents;
  bool has_agents = false;
  uint8_t agents;
  int agents_delta = 0;
  bool has_limit = false;
  uint8_t limit;
  bool has_kind = false;
  Kind kind;
};

Kind kind_named(const char* name) {
  if (strcmp(name, "code") == 0) return Kind::Code;
  if (strcmp(name, "read") == 0) return Kind::Read;
  if (strcmp(name, "run") == 0) return Kind::Run;
  if (strcmp(name, "web") == 0) return Kind::Web;
  if (strcmp(name, "agent") == 0) return Kind::Agent;
  return Kind::Other;
}

void parse_extras(const char* p, Extras* e) {
  char item[40];
  for (;;) {
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '|') {
      p++;
      if (*p == ' ') p++;
      copy_text(e->text, sizeof(e->text), p);
      e->has_text = true;
      return;
    }
    if (!word(&p, item, sizeof(item))) return;
    // Item desconhecido é ignorado: uma versão mais nova do hook pode mandar
    // chaves que esta ainda não conhece.
    if (item[1] != '=') continue;
    const char* value = item + 2;
    uint32_t n;
    switch (item[0]) {
      case 'p':
        strncpy(e->project, value, sizeof(e->project) - 1);
        e->project[sizeof(e->project) - 1] = '\0';
        e->has_project = true;
        break;
      case 'c':
        e->has_context = percent(value, &e->context);
        break;
      case 'l':
        e->has_limit = percent(value, &e->limit);
        break;
      case 'u':
        e->has_cents = number(value, &e->cents);
        break;
      case 'k':
        e->kind = kind_named(value);
        e->has_kind = true;
        break;
      case 'a':
        if (strcmp(value, "+1") == 0) {
          e->agents_delta = 1;
        } else if (strcmp(value, "-1") == 0) {
          e->agents_delta = -1;
        } else if (number(value, &n)) {
          e->agents = static_cast<uint8_t>(n > 99 ? 99 : n);
          e->has_agents = true;
        }
        break;
    }
  }
}

}  // namespace

Tracker::Session* Tracker::find(Source source, const char* id) {
  for (Session& s : sessions_)
    if (s.used && s.source == source && strcmp(s.id, id) == 0) return &s;
  return nullptr;
}

Tracker::Session* Tracker::allocate(uint32_t now) {
  Session* oldest = &sessions_[0];
  for (Session& s : sessions_) {
    if (!s.used) return &s;
    if (now - s.updated > now - oldest->updated) oldest = &s;
  }
  return oldest;
}

void Tracker::expire(uint32_t now) {
  for (Session& s : sessions_) {
    if (!s.used) continue;
    if (now - s.updated > kStaleMs) {
      s.used = false;
    } else if (s.state == State::Done && now - s.since > kDoneMs) {
      s.state = State::Idle;
      s.since = now;
    }
  }
}

const Tracker::Session* Tracker::most_urgent(uint32_t now) const {
  const Session* best = nullptr;
  for (const Session& s : sessions_) {
    if (!s.used) continue;
    if (!best || priority(s.state) > priority(best->state) ||
        (priority(s.state) == priority(best->state) && now - s.since < now - best->since)) {
      best = &s;
    }
  }
  return best;
}

bool Tracker::handle(const char* line, uint32_t now) {
  char source_name[8], state_name[10], id[12];
  if (!word(&line, source_name, sizeof(source_name))) return false;
  if (!word(&line, state_name, sizeof(state_name))) {
    if (strcmp(source_name, "reset") != 0) return false;
    for (Session& s : sessions_) s.used = false;
    limit_ = kUnknown;
    return true;
  }
  if (!word(&line, id, sizeof(id))) strcpy(id, "-");

  Source source;
  if (strcmp(source_name, "pc") == 0) source = Source::Pc;
  else if (strcmp(source_name, "cloud") == 0) source = Source::Cloud;
  else if (strcmp(source_name, "phone") == 0) source = Source::Phone;
  else return false;

  const bool info = strcmp(state_name, "info") == 0;
  const bool end = strcmp(state_name, "end") == 0;
  State state = State::Idle;
  if (info || end || strcmp(state_name, "start") == 0 || strcmp(state_name, "idle") == 0) state = State::Idle;
  else if (strcmp(state_name, "thinking") == 0) state = State::Thinking;
  else if (strcmp(state_name, "working") == 0) state = State::Working;
  else if (strcmp(state_name, "waiting") == 0) state = State::Waiting;
  else if (strcmp(state_name, "done") == 0) state = State::Done;
  else return false;

  Session* s = find(source, id);

  if (end) {
    if (s) s->used = false;
    return true;
  }

  Extras extras;
  parse_extras(line, &extras);
  if (extras.has_limit) limit_ = extras.limit;

  if (info) {
    if (!s) return true;
  } else if (!s) {
    s = allocate(now);
    *s = Session();
    s->used = true;
    strcpy(s->id, id);
    s->source = source;
    s->state = state;
    s->since = now;
  } else if (s->state != state) {
    s->state = state;
    s->since = now;
  }
  s->updated = now;

  // Uma sessão que recomeça não herda subagentes de antes.
  if (strcmp(state_name, "start") == 0) s->agents = 0;
  if (extras.has_project) strcpy(s->project, extras.project);
  if (extras.has_text) strcpy(s->text, extras.text);
  if (extras.has_kind) s->kind = extras.kind;
  if (extras.has_context) s->context = extras.context;
  if (extras.has_cents) s->cents = extras.cents;
  if (extras.has_agents) s->agents = extras.agents;
  if (extras.agents_delta > 0 && s->agents < 99) s->agents++;
  if (extras.agents_delta < 0 && s->agents > 0) s->agents--;
  return true;
}

View Tracker::view(uint32_t now) {
  expire(now);

  uint8_t count = 0;
  for (const Session& s : sessions_)
    if (s.used) count++;

  View v{State::Sleep, Source::Pc, count, now, 0, false};
  const Session* best = most_urgent(now);
  if (!best) return v;

  v.source = best->source;
  v.since = now - best->since;
  v.state = best->state;
  if (best->state == State::Idle && v.since > kSleepMs) v.state = State::Sleep;
  return v;
}

void Tracker::scene(uint32_t now, Scene* out) {
  expire(now);

  out->count = 0;
  out->urgent = 0;
  out->limit = limit_;
  out->now = now;
  out->offline = false;

  const Session* best = most_urgent(now);
  for (const Session& s : sessions_) {
    if (!s.used) continue;
    if (&s == best) out->urgent = out->count;
    Row& row = out->rows[out->count++];
    row.source = s.source;
    row.kind = s.kind;
    row.since = now - s.since;
    row.state = s.state == State::Idle && row.since > kSleepMs ? State::Sleep : s.state;
    strcpy(row.id, s.id);
    strcpy(row.project, s.project);
    strcpy(row.text, s.text);
    row.context = s.context;
    row.cents = s.cents;
    row.agents = s.agents;
  }
}

}  // namespace hud
