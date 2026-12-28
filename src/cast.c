#include "cast.h"

#define SK1 0xfff5d6bc
#define SK2 0xfff0c8a4
#define SK3 0xffe0ae84
#define SK4 0xffc68a5c
#define SK5 0xff8f5c3c
#define SK6 0xff6a4430
#define BLK 0xff16120f
#define BRN 0xff43291a
#define AUB 0xff7a3a1c
#define BLD 0xffc99a4e
#define GRY 0xffc4bfb6

const Character cast[NCAST] = {
    /*  name       tier  loose aggr  bluff sticky skill  voice   skin hair shirt background  hair beard glasses hat jaw age */
    {"Earl",       0, {0.52f, 0.22f, 0.12f, 0.85f, 0.10f}, 2, {SK2, GRY, 0xff6b4a34, 0xff5c5a3c, 1, 2, 0, 2, 0.8f, 1}},
    {"Dottie",     0, {0.44f, 0.15f, 0.06f, 0.75f, 0.12f}, 0, {SK1, 0xffd6d2ca, 0xff8a5a8a, 0xff504038, 3, 0, 1, 0, 0.2f, 1}},
    {"Marcus",     0, {0.56f, 0.60f, 0.50f, 0.60f, 0.15f}, 1, {SK5, BLK, 0xffb8862c, 0xff3c4a5c, 1, 4, 0, 1, 0.6f, 0}},
    {"Priya",      0, {0.40f, 0.30f, 0.18f, 0.55f, 0.25f}, 4, {SK4, BLK, 0xff2d6f8a, 0xff5c4a3c, 2, 0, 0, 0, 0.1f, 0}},
    {"Big Lou",    0, {0.60f, 0.45f, 0.30f, 0.90f, 0.05f}, 4, {SK3, BRN, 0xff8c2a2a, 0xff4a3c30, 0, 3, 0, 0, 1.0f, 0}},
    {"Kenji",      0, {0.38f, 0.20f, 0.10f, 0.60f, 0.28f}, 3, {SK2, BLK, 0xff3d5a4c, 0xff3a4660, 5, 0, 3, 0, 0.4f, 0}},
    {"Tasha",      0, {0.50f, 0.55f, 0.40f, 0.50f, 0.20f}, 1, {SK6, BLK, 0xffa8324a, 0xff4c3040, 4, 0, 0, 0, 0.3f, 0}},
    {"Walt",       0, {0.35f, 0.12f, 0.03f, 0.70f, 0.15f}, 2, {SK2, GRY, 0xff4a5a3c, 0xff40403a, 1, 0, 3, 5, 0.5f, 1}},
    {"Sofia",      1, {0.28f, 0.55f, 0.25f, 0.30f, 0.60f}, 0, {SK3, BRN, 0xff7a2630, 0xff2f4a4c, 6, 0, 0, 0, 0.2f, 0}},
    {"Dmitri",     1, {0.33f, 0.72f, 0.45f, 0.25f, 0.60f}, 2, {SK1, BLD, 0xff2a2c34, 0xff3a3448, 1, 1, 0, 0, 0.9f, 0}},
    {"Amina",      1, {0.23f, 0.50f, 0.18f, 0.22f, 0.65f}, 3, {SK4, BLK, 0xff2f7f78, 0xff3a4660, 2, 0, 0, 3, 0.2f, 0}},
    {"Cal",        1, {0.36f, 0.40f, 0.22f, 0.55f, 0.50f}, 4, {SK2, AUB, 0xff466a8a, 0xff54483a, 5, 3, 0, 0, 0.6f, 0}},
    {"Rosalind",   1, {0.20f, 0.45f, 0.12f, 0.25f, 0.62f}, 3, {SK1, GRY, 0xff34405c, 0xff4a3c5c, 6, 0, 3, 0, 0.2f, 1}},
    {"Jamal",      1, {0.30f, 0.65f, 0.32f, 0.30f, 0.65f}, 0, {SK6, BLK, 0xffd0c8b8, 0xff3c5c4a, 1, 1, 1, 0, 0.5f, 0}},
    {"Mei",        1, {0.26f, 0.60f, 0.30f, 0.20f, 0.68f}, 1, {SK2, BLK, 0xff8a3a5a, 0xff34504c, 6, 0, 0, 4, 0.1f, 0}},
    {"Hank",       1, {0.31f, 0.35f, 0.10f, 0.45f, 0.50f}, 2, {SK3, BRN, 0xff5c4632, 0xff4c4438, 1, 2, 0, 1, 0.8f, 1}},
    {"Viktor",     2, {0.25f, 0.80f, 0.42f, 0.15f, 0.95f}, 3, {SK1, BRN, 0xff1f2128, 0xff30343e, 5, 1, 2, 0, 0.6f, 0}},
    {"Nadia",      2, {0.27f, 0.75f, 0.40f, 0.18f, 0.92f}, 1, {SK3, AUB, 0xff20494a, 0xff3e2f3c, 2, 0, 0, 0, 0.2f, 0}},
    {"Solomon",    2, {0.22f, 0.65f, 0.30f, 0.15f, 0.95f}, 3, {SK6, BLK, 0xff2a2c34, 0xff4c3a30, 0, 4, 2, 0, 0.7f, 0}},
    {"Ingrid",     2, {0.24f, 0.78f, 0.45f, 0.12f, 0.93f}, 0, {SK1, BLD, 0xffe2ddd2, 0xff34485c, 3, 0, 0, 0, 0.3f, 0}},
    {"The Prof",   2, {0.21f, 0.60f, 0.35f, 0.18f, 1.00f}, 3, {SK2, GRY, 0xff5a3c34, 0xff3a4434, 4, 3, 1, 0, 0.4f, 1}},
    {"Ace Moreno", 2, {0.32f, 0.90f, 0.60f, 0.20f, 0.88f}, 1, {SK4, BLK, 0xff7a1f2c, 0xff44343a, 5, 4, 2, 0, 0.5f, 0}},
    {"Lucille",    2, {0.23f, 0.70f, 0.33f, 0.15f, 0.92f}, 0, {SK5, GRY, 0xff5a3a7a, 0xff3c3a4c, 4, 0, 1, 0, 0.3f, 1}},
    {"Tomas",      2, {0.28f, 0.82f, 0.48f, 0.18f, 0.90f}, 2, {SK3, BLK, 0xff34403a, 0xff3a3a30, 1, 3, 0, 5, 0.7f, 0}},
};

static const char *const lines[5][SAY_COUNT][3] = {
    {   /* friendly */
        {"Evening, everyone.", "Good to see you.", "Is this seat taken?"},
        {"Oh, lovely!", "I'll take it, thank you.", "That worked out."},
        {"Well played.", "Nice hand.", "You had it. Good for you."},
        {"Nobody? All right then.", "Thank you kindly.", "That was easier than I thought."},
        {"Not this time.", "I believe you.", "Too rich for me."},
        {"Let's make it interesting.", "A little more, please.", "I like this one."},
        {"That's me done. Good luck, all!", "It was fun while it lasted.", "Good game, everyone."},
        {"Hooray for us!", "That's more like it.", "Lovely cards."},
        {"Oh, one too many.", "Ah well.", "I had to try."},
        {"Of course they had it.", "Ouch. Next hand!", "The dealer is hot tonight."}},
    {   /* cocky */
        {"Hope you brought chips.", "Deal me in.", "Which one of you is the good one?"},
        {"Too easy.", "Read you like a book.", "Stack 'em up."},
        {"Lucky.", "You got there. Sure.", "Enjoy it, it's a loan."},
        {"Want to see it? No.", "That's what I thought.", "Scared money."},
        {"I'll let you have that one.", "Fine. Take it.", "Next."},
        {"Your move.", "Got the nerve?", "Raise. Obviously."},
        {"I'll be back.", "Unreal. Unreal!", "Rigged. I'm kidding. Mostly."},
        {"Pay the genius.", "Called it.", "That's how it's done."},
        {"That card was not in the plan.", "Seriously?", "Whatever."},
        {"You have got to be joking.", "Check that shoe.", "Come on!"}},
    {   /* gruff */
        {"Evening.", "Cards.", "Let's play."},
        {"Yep.", "About time.", "Hmph. Good."},
        {"Hmph.", "Figures.", "Every time."},
        {"Smart fold.", "Mine.", "Moving on."},
        {"Nope.", "Garbage.", "Not paying for that."},
        {"More.", "Price went up.", "Raise it."},
        {"That's it. I'm out.", "Need some air.", "Bah."},
        {"Fine by me.", "I'll take it.", "Finally."},
        {"Bust. Naturally.", "Ten. Always a ten.", "Bah."},
        {"Course it is.", "Dealer never misses.", "Typical."}},
    {   /* quiet */
        {"Hello.", "Good evening.", "Good luck."},
        {"Thank you.", "Good.", "A fair result."},
        {"Good hand.", "Interesting.", "I see."},
        {"Thank you.", "Mm-hm.", "Very well."},
        {"Fold.", "Your pot.", "I'll wait."},
        {"Raise.", "Let's see.", "I think so."},
        {"Well played, all.", "Good night.", "Thank you for the game."},
        {"Good.", "As expected.", "Nice."},
        {"Unfortunate.", "The odds said hit.", "Hm."},
        {"It happens.", "Variance.", "Hm. Next."}},
    {   /* chatty */
        {"I feel lucky tonight!", "My horoscope said play cards.", "Hi hi hi, what did I miss?"},
        {"I knew it! I KNEW it!", "My lucky sock did that.", "Dinner's on me!"},
        {"No way! Did you see that?", "I had a feeling about that river.", "My cousin always does that to me."},
        {"Ha! You'll never know.", "Ooh, I got away with one.", "I was so nervous!"},
        {"My gut says no.", "I can't watch.", "If I call, I'll lose. I always do."},
        {"Something's telling me go!", "Here we gooo.", "Don't look at my face."},
        {"Well, that's the rent.", "Same time tomorrow?", "I should have stayed home!"},
        {"Woo! Drinks!", "Did everybody win? Everybody won!", "That's the good stuff."},
        {"Why did I hit? WHY?", "I heard a voice say hit.", "Nobody tell my family."},
        {"The dealer has a rabbit's foot.", "I felt a chill just then!", "Boo! Boo, I say."}},
};

const char *cast_line(int who, int what, Rng *r) { return lines[cast[who].voice][what][rng_int(r, 3)]; }
