#include "angband.h"
#include "datafile.h"
#include "player-vocation.h"

struct vocation *vocations;

const struct vocation *vocation_lookup(const char *id)
{
	const struct vocation *v;
	if (!id) return NULL;
	for (v = vocations; v; v = v->next)
		if (streq(v->id, id)) return v;
	return NULL;
}

static bool valid_id(const char *id)
{
	const char *p;
	if (!id || !*id || strlen(id) > 63) return false;
	for (p = id; *p; p++)
		if (!(*p >= 'a' && *p <= 'z') &&
			!(*p >= '0' && *p <= '9') && *p != '_' && *p != '-')
			return false;
	return true;
}

static enum parser_error parse_vocation(struct parser *p)
{
	const char *id = parser_getsym(p, "id");
	struct vocation *v;
	if (!valid_id(id)) return PARSE_ERROR_INVALID_VALUE;
	if (vocation_lookup(id)) return PARSE_ERROR_DUPLICATED_SYMBOL;
	v = mem_zalloc(sizeof(*v));
	v->id = string_make(id);
	v->name = string_make(parser_getstr(p, "name"));
	v->next = vocations;
	vocations = v;
	parser_setpriv(p, v);
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_rank(struct parser *p)
{
	struct vocation *v = parser_priv(p);
	struct vocation_rank **tail, *r;
	uint32_t victories = parser_getuint(p, "victories");
	if (!v) return PARSE_ERROR_MISSING_RECORD_HEADER;
	tail = &v->ranks;
	while (*tail) {
		if ((*tail)->victories >= victories) return PARSE_ERROR_INVALID_VALUE;
		tail = &(*tail)->next;
	}
	if (!v->ranks && victories != 0) return PARSE_ERROR_INVALID_VALUE;
	r = mem_zalloc(sizeof(*r));
	r->victories = victories;
	*tail = r;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_skill(struct parser *p)
{
	struct vocation *v = parser_priv(p);
	struct vocation_rank *r;
	struct vocation_skill *s;
	const char *id = parser_getsym(p, "id");
	if (!v || !v->ranks) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (!valid_id(id)) return PARSE_ERROR_INVALID_VALUE;
	for (r = v->ranks; r; r = r->next) {
		for (s = r->skills; s; s = s->next)
			if (streq(s->id, id)) return PARSE_ERROR_DUPLICATED_SYMBOL;
		if (!r->next) break;
	}
	s = mem_zalloc(sizeof(*s));
	s->id = string_make(id);
	s->next = r->skills;
	r->skills = s;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_requirement(struct parser *p)
{
	struct vocation *v = parser_priv(p);
	const struct vocation *required;
	struct vocation_requirement *req;
	const struct vocation_rank *r;
	unsigned int rank = parser_getuint(p, "rank"), count = 0;
	if (!v) return PARSE_ERROR_MISSING_RECORD_HEADER;
	required = vocation_lookup(parser_getsym(p, "id"));
	if (!required || required == v || !rank) return PARSE_ERROR_INVALID_VALUE;
	for (r = required->ranks; r; r = r->next) count++;
	if (rank > count) return PARSE_ERROR_INVALID_VALUE;
	for (req = v->requirements; req; req = req->next)
		if (req->vocation == required) return PARSE_ERROR_DUPLICATED_SYMBOL;
	req = mem_zalloc(sizeof(*req));
	req->vocation = required;
	req->rank = rank;
	req->next = v->requirements;
	v->requirements = req;
	return PARSE_ERROR_NONE;
}

static struct parser *init_parse_vocation(void)
{
	struct parser *p = parser_new();
	parser_reg(p, "vocation sym id str name", parse_vocation);
	parser_reg(p, "rank uint victories", parse_rank);
	parser_reg(p, "learn sym id", parse_skill);
	parser_reg(p, "requires sym id uint rank", parse_requirement);
	return p;
}

static errr run_parse_vocation(struct parser *p)
{
	return parse_file_quit_not_found(p, "vocation");
}

static errr finish_parse_vocation(struct parser *p)
{
	struct vocation *v;
	for (v = vocations; v; v = v->next)
		if (!v->ranks) return PARSE_ERROR_MISSING_FIELD;
	parser_destroy(p);
	return 0;
}

static void free_skills(struct vocation_skill *s)
{
	while (s) {
		struct vocation_skill *next = s->next;
		string_free(s->id);
		mem_free(s);
		s = next;
	}
}

static void cleanup_vocations(void)
{
	while (vocations) {
		struct vocation *v = vocations;
		vocations = v->next;
		while (v->ranks) {
			struct vocation_rank *r = v->ranks;
			v->ranks = r->next;
			free_skills(r->skills);
			mem_free(r);
		}
		while (v->requirements) {
			struct vocation_requirement *req = v->requirements;
			v->requirements = req->next;
			mem_free(req);
		}
		string_free(v->id);
		string_free(v->name);
		mem_free(v);
	}
}

struct file_parser vocation_parser = {
	"vocation", init_parse_vocation, run_parse_vocation,
	finish_parse_vocation, cleanup_vocations
};

static struct vocation_progress *find_progress(const struct vocation_state *state,
	const struct vocation *v)
{
	struct vocation_progress *p;
	for (p = state->progress; p; p = p->next)
		if (p->vocation == v) return p;
	return NULL;
}

unsigned int vocation_rank(const struct vocation_state *state,
	const struct vocation *v)
{
	const struct vocation_progress *p = find_progress(state, v);
	const struct vocation_rank *r;
	unsigned int rank = 0;
	if (!p) return 0;
	for (r = v->ranks; r && p->victories >= r->victories; r = r->next)
		rank++;
	return rank;
}

bool vocation_has_skill(const struct vocation_state *state, const char *id)
{
	const struct vocation_skill *s;
	for (s = state->learned; s; s = s->next)
		if (streq(s->id, id)) return true;
	return false;
}

static void learn_available(struct vocation_state *state,
	const struct vocation_progress *progress)
{
	const struct vocation_rank *r;
	for (r = progress->vocation->ranks;
		r && progress->victories >= r->victories; r = r->next) {
		const struct vocation_skill *s;
		for (s = r->skills; s; s = s->next) {
			struct vocation_skill *learned;
			if (vocation_has_skill(state, s->id)) continue;
			learned = mem_zalloc(sizeof(*learned));
			learned->id = string_make(s->id);
			learned->next = state->learned;
			state->learned = learned;
		}
	}
}

enum vocation_result vocation_choose(struct vocation_state *state, const char *id)
{
	const struct vocation *v = vocation_lookup(id);
	const struct vocation_requirement *req;
	struct vocation_progress *progress;
	if (!v) return VOCATION_UNKNOWN;
	for (req = v->requirements; req; req = req->next)
		if (vocation_rank(state, req->vocation) < req->rank)
			return VOCATION_LOCKED;
	progress = find_progress(state, v);
	if (!progress) {
		progress = mem_zalloc(sizeof(*progress));
		progress->vocation = v;
		progress->next = state->progress;
		state->progress = progress;
	}
	state->current = v;
	learn_available(state, progress);
	return VOCATION_OK;
}

enum vocation_result vocation_victory(struct vocation_state *state)
{
	struct vocation_progress *p;
	const struct vocation_rank *r;
	if (!state->current) return VOCATION_INACTIVE;
	p = find_progress(state, state->current);
	assert(p);
	for (r = p->vocation->ranks; r->next; r = r->next) {}
	if (p->victories >= r->victories) return VOCATION_MASTERED;
	p->victories++;
	learn_available(state, p);
	return VOCATION_OK;
}

void vocation_state_clear(struct vocation_state *state)
{
	while (state->progress) {
		struct vocation_progress *p = state->progress;
		state->progress = p->next;
		mem_free(p);
	}
	free_skills(state->learned);
	state->learned = NULL;
	state->current = NULL;
}
