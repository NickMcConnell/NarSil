Vocation foundation
===================

The vocation module is not yet connected to character creation, combat, saves,
or the user interface.  No vocation content is enabled.

``lib/gamedata/vocation.txt`` defines vocations independently of their source
game.  IDs use lowercase letters, digits, underscores, and hyphens; keep them
stable and namespace them by game when appropriate.  Each record has this form::

    vocation:example-basic:Example
    rank:0
    learn:example-skill
    rank:10
    learn:example-other-skill

    vocation:example-advanced:Advanced
    requires:example-basic:2
    rank:0

Ranks are numbered from one; their victory thresholds are cumulative and must
increase, starting at zero.  ``requires`` names an already declared vocation
and minimum rank.  Multiple requirements must all be met.  ``learn`` assigns a
stable skill ID to the preceding rank; the same ID can occur in different
vocations.  Switching retains progress and learned IDs.  The caller determines
which victories qualify.

These are illustrative IDs, not game content.  Skill effects, persistence,
eligible-victory rules, and the PSX vocation catalog still need implementation.
