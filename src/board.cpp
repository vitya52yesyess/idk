// board.cpp — see board.hpp.
#include "board.hpp"

#include <cctype>
#include <random>
#include <sstream>
#include <utility>

#include "bitboard.hpp"
#include "magic.hpp"

namespace idk {
namespace {

uint64_t zobristPiece[2][6][64];
uint64_t zobristSide;
uint64_t zobristCastling[16];
uint64_t zobristEp[8];

int pieceFromChar(char c) {
    switch (std::tolower(static_cast<unsigned char>(c))) {
        case 'p': return PAWN;
        case 'n': return KNIGHT;
        case 'b': return BISHOP;
        case 'r': return ROOK;
        case 'q': return QUEEN;
        case 'k': return KING;
        default: return NONE;
    }
}

char charFromPiece(int piece, int color) {
    static constexpr char kWhite[6] = {'P', 'N', 'B', 'R', 'Q', 'K'};
    static constexpr char kBlack[6] = {'p', 'n', 'b', 'r', 'q', 'k'};
    return color == WHITE ? kWhite[piece] : kBlack[piece];
}

}  // namespace

void initZobrist() {
    std::mt19937_64 rng(0xD1B54A32D192ED03ULL);  // fixed seed: deterministic
    for (int c = 0; c < 2; ++c)
        for (int p = 0; p < 6; ++p)
            for (int sq = 0; sq < 64; ++sq) zobristPiece[c][p][sq] = rng();
    zobristSide = rng();
    for (int i = 0; i < 16; ++i) zobristCastling[i] = rng();
    for (int i = 0; i < 8; ++i) zobristEp[i] = rng();
}

std::string Move::toString() const {
    if (isNull()) return "0000";
    std::string s = squareName(from()) + squareName(to());
    if (isPromotion()) {
        char c = 'q';
        switch (promotion()) {
            case QUEEN: c = 'q'; break;
            case ROOK: c = 'r'; break;
            case BISHOP: c = 'b'; break;
            case KNIGHT: c = 'n'; break;
            default: break;
        }
        s += c;
    }
    return s;
}

void Board::reset() {
    for (int c = 0; c < 2; ++c) {
        for (int p = 0; p < 6; ++p) pieces[c][p] = 0;
        occupied[c] = 0;
    }
    all = 0;
    side = WHITE;
    castling = 0;
    ep = -1;
    halfmove = 0;
    fullmove = 1;
    key = 0;
    history.clear();
    gameHistory.clear();
}

void Board::setStartPos() {
    setFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

bool Board::setFEN(const std::string& fen) {
    std::istringstream in(fen);
    std::string placement, sideStr, castleStr, epStr, hmStr, fmStr, extra;
    if (!(in >> placement >> sideStr >> castleStr >> epStr >> hmStr >> fmStr) ||
        (in >> extra))
        return false;

    auto parseCounter = [](const std::string& text, int& value) {
        std::istringstream counter(text);
        char trailing;
        return static_cast<bool>(counter >> value) && !(counter >> trailing);
    };
    int hm = 0, fm = 1;
    if (!parseCounter(hmStr, hm) || !parseCounter(fmStr, fm) || hm < 0 || fm < 1 ||
        (sideStr != "w" && sideStr != "b"))
        return false;

    // Parse into a temporary board so a malformed FEN leaves this board
    // untouched.
    Board parsed;
    parsed.reset();
    int rank = 7, file = 0;
    int kings[2] = {0, 0};
    for (char c : placement) {
        if (c == '/') {
            if (file != 8 || rank == 0) return false;
            --rank;
            file = 0;
        } else if (c >= '1' && c <= '8') {
            file += c - '0';
            if (file > 8) return false;
        } else {
            const int piece = pieceFromChar(c);
            if (piece == NONE || file >= 8 || rank < 0) return false;
            const int color = std::isupper(static_cast<unsigned char>(c)) ? WHITE : BLACK;
            const Square sq = makeSquare(file, rank);
            if ((parsed.all & bit(sq)) != 0) return false;
            parsed.pieces[color][piece] |= bit(sq);
            parsed.occupied[color] |= bit(sq);
            parsed.all |= bit(sq);
            if (piece == KING) ++kings[color];
            ++file;
        }
    }
    if (rank != 0 || file != 8 || kings[WHITE] != 1 || kings[BLACK] != 1) return false;

    parsed.side = (sideStr == "b") ? BLACK : WHITE;
    if (castleStr != "-") {
        if (castleStr.empty()) return false;
        for (char c : castleStr) {
            int right = 0;
            if (c == 'K') right = CASTLE_WK;
            else if (c == 'Q') right = CASTLE_WQ;
            else if (c == 'k') right = CASTLE_BK;
            else if (c == 'q') right = CASTLE_BQ;
            else return false;
            if ((parsed.castling & right) != 0) return false;
            parsed.castling |= right;
        }
    }

    parsed.ep = -1;
    if (epStr != "-") {
        if (epStr.size() != 2) return false;
        const int f = epStr[0] - 'a';
        const int r = epStr[1] - '1';
        if (f < 0 || f >= 8 || (r != 2 && r != 5)) return false;
        // The target square is behind the pawn which just made a double
        // push: rank 3 for Black to move, rank 6 for White to move.
        if ((parsed.side == WHITE && r != 5) || (parsed.side == BLACK && r != 2))
            return false;
        parsed.ep = makeSquare(f, r);
        if ((parsed.all & bit(parsed.ep)) != 0) return false;
    }
    parsed.halfmove = hm;
    parsed.fullmove = fm;
    parsed.key = parsed.computeKey();
    parsed.gameHistory.push_back(parsed.key);
    *this = std::move(parsed);
    return true;
}

std::string Board::toFEN() const {
    std::string fen;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const Square sq = makeSquare(file, rank);
            int piece = NONE, color = WHITE;
            for (int c = 0; c < 2; ++c) {
                for (int p = 0; p < 6; ++p) {
                    if (pieces[c][p] & bit(sq)) {
                        piece = p;
                        color = c;
                    }
                }
            }
            if (piece == NONE) {
                empty++;
            } else {
                if (empty > 0) {
                    fen += static_cast<char>('0' + empty);
                    empty = 0;
                }
                fen += charFromPiece(piece, color);
            }
        }
        if (empty > 0) fen += static_cast<char>('0' + empty);
        if (rank > 0) fen += '/';
    }
    fen += (side == WHITE) ? " w " : " b ";
    std::string cs;
    if (castling & CASTLE_WK) cs += 'K';
    if (castling & CASTLE_WQ) cs += 'Q';
    if (castling & CASTLE_BK) cs += 'k';
    if (castling & CASTLE_BQ) cs += 'q';
    fen += cs.empty() ? "-" : cs;
    fen += ' ';
    fen += (ep == -1) ? "-" : squareName(ep);
    fen += ' ' + std::to_string(halfmove) + ' ' + std::to_string(fullmove);
    return fen;
}

std::string Board::toString() const {
    std::string out;
    for (int rank = 7; rank >= 0; --rank) {
        out += std::to_string(rank + 1) + " ";
        for (int file = 0; file < 8; ++file) {
            const Square sq = makeSquare(file, rank);
            char c = '.';
            for (int col = 0; col < 2; ++col)
                for (int p = 0; p < 6; ++p)
                    if (pieces[col][p] & bit(sq)) c = charFromPiece(p, col);
            out += c;
            out += ' ';
        }
        out += '\n';
    }
    out += "  a b c d e f g h\n";
    out += (side == WHITE) ? "White to move\n" : "Black to move\n";
    return out;
}

bool Board::hasLegalEnPassantCapture() const {
    if (ep < 0) return false;
    const int us = side;
    const int them = opposite(us);
    const Square capSq = (us == WHITE) ? ep - 8 : ep + 8;
    if (capSq < 0 || capSq >= 64 || (all & bit(ep)) != 0 ||
        (pieces[them][PAWN] & bit(capSq)) == 0)
        return false;

    // Find friendly pawns which could capture on `ep`. The reverse pawn
    // attack table gives exactly those source squares.
    const Bitboard fromMask = pawnAttacks(ep, them) & pieces[us][PAWN];
    if (fromMask == 0) return false;
    const Square king = kingSquare(us);
    if (king >= 64) return false;

    for (BitIterator it(fromMask); it;) {
        const Square from = it.next();
        // Simulate just the bitboards affected by this en passant capture.
        // This avoids copying the board (and its undo/repetition stacks).
        const Bitboard newAll = (all & ~bit(from) & ~bit(capSq)) | bit(ep);
        const Bitboard enemyPawns = pieces[them][PAWN] & ~bit(capSq);
        auto attacked = [&](Square sq) {
            if (pawnAttacks(sq, us) & enemyPawns) return true;
            if (knightAttacks(sq) & pieces[them][KNIGHT]) return true;
            if (kingAttacks(sq) & pieces[them][KING]) return true;
            if (bishopAttacks(sq, newAll) &
                (pieces[them][BISHOP] | pieces[them][QUEEN]))
                return true;
            if (rookAttacks(sq, newAll) & (pieces[them][ROOK] | pieces[them][QUEEN]))
                return true;
            return false;
        };
        if (!attacked(king)) return true;
    }
    return false;
}

uint64_t Board::computeKey() const {
    uint64_t k = 0;
    for (int c = 0; c < 2; ++c)
        for (int p = 0; p < 6; ++p)
            for (BitIterator it(pieces[c][p]); it; ) k ^= zobristPiece[c][p][it.next()];
    if (side == BLACK) k ^= zobristSide;
    k ^= zobristCastling[castling];
    if (ep != -1 && hasLegalEnPassantCapture()) k ^= zobristEp[fileOf(ep)];
    return k;
}

bool Board::isSquareAttacked(Square sq, int byColor) const {
    // To find pawns attacking `sq`, use the opposite color's pawn attacks
    // from `sq` and intersect them with the attackers' pawns.
    if (pawnAttacks(sq, opposite(byColor)) & pieces[byColor][PAWN]) return true;
    if (knightAttacks(sq) & pieces[byColor][KNIGHT]) return true;
    if (kingAttacks(sq) & pieces[byColor][KING]) return true;
    if (bishopAttacks(sq, all) & (pieces[byColor][BISHOP] | pieces[byColor][QUEEN])) return true;
    if (rookAttacks(sq, all) & (pieces[byColor][ROOK] | pieces[byColor][QUEEN])) return true;
    return false;
}

int Board::generateMoves(Move* moves, bool capturesOnly) const {
    int n = 0;
    const int us = side;
    const int them = opposite(us);
    const Bitboard own = occupied[us];
    const Bitboard opp = occupied[them];
    const Bitboard empty = ~all;

    auto addMove = [&](Square from, Square to, int piece, int captured, int promo,
                       uint32_t flags) {
        moves[n++] = Move::make(from, to, piece, captured, promo, flags);
    };
    auto capturedOn = [&](Square to) -> int {
        for (int p = 0; p < 6; ++p)
            if (pieces[them][p] & bit(to)) return p;
        return NONE;
    };

    // ---- Pawns ----
    const Square epCapSq = (ep == -1) ? -1 : ((us == WHITE) ? ep - 8 : ep + 8);
    Bitboard epCapture = 0;
    if (epCapSq >= 0 && epCapSq < 64 && (pieces[them][PAWN] & bit(epCapSq)) != 0)
        epCapture = bit(ep);
    for (BitIterator it(pieces[us][PAWN]); it;) {
        const Square from = it.next();
        const int r = rankOf(from);
        const int dir = (us == WHITE) ? 8 : -8;
        const int startRank = (us == WHITE) ? 1 : 6;
        const int promoRank = (us == WHITE) ? 7 : 0;

        // Pushes
        const Square one = from + dir;
        if (one >= 0 && one < 64 && (empty & bit(one))) {
            if (rankOf(one) == promoRank) {
                for (int promo : {QUEEN, ROOK, BISHOP, KNIGHT})
                    addMove(from, one, PAWN, NONE, promo, FLAG_NONE);
            } else if (!capturesOnly) {
                addMove(from, one, PAWN, NONE, NONE, FLAG_NONE);
                // Double push
                const Square two = from + 2 * dir;
                if (r == startRank && (empty & bit(two)))
                    addMove(from, two, PAWN, NONE, NONE, FLAG_DOUBLE_PUSH);
            }
        }
        // Captures (including en passant)
        const Bitboard caps = pawnAttacks(from, us) & (opp | epCapture);
        for (BitIterator cit(caps); cit;) {
            const Square to = cit.next();
            if (to == ep) {
                addMove(from, to, PAWN, PAWN, NONE, FLAG_CAPTURE | FLAG_EN_PASSANT);
            } else if (rankOf(to) == promoRank) {
                const int cap = capturedOn(to);
                for (int promo : {QUEEN, ROOK, BISHOP, KNIGHT})
                    addMove(from, to, PAWN, cap, promo, FLAG_CAPTURE);
            } else {
                addMove(from, to, PAWN, capturedOn(to), NONE, FLAG_CAPTURE);
            }
        }
    }

    // ---- Knights ----
    for (BitIterator it(pieces[us][KNIGHT]); it;) {
        const Square from = it.next();
        Bitboard att = knightAttacks(from) & ~own;
        if (capturesOnly) att &= opp;
        for (BitIterator ait(att); ait;) {
            const Square to = ait.next();
            const bool cap = (opp & bit(to)) != 0;
            addMove(from, to, KNIGHT, cap ? capturedOn(to) : NONE, NONE,
                    cap ? FLAG_CAPTURE : FLAG_NONE);
        }
    }

    // ---- Sliders ----
    auto genSliders = [&](int piece, bool diagonal, bool straight) {
        for (BitIterator it(pieces[us][piece]); it;) {
            const Square from = it.next();
            Bitboard att = 0;
            if (diagonal) att |= bishopAttacks(from, all);
            if (straight) att |= rookAttacks(from, all);
            att &= ~own;
            if (capturesOnly) att &= opp;
            for (BitIterator ait(att); ait;) {
                const Square to = ait.next();
                const bool cap = (opp & bit(to)) != 0;
                addMove(from, to, piece, cap ? capturedOn(to) : NONE, NONE,
                        cap ? FLAG_CAPTURE : FLAG_NONE);
            }
        }
    };
    genSliders(BISHOP, true, false);
    genSliders(ROOK, false, true);
    genSliders(QUEEN, true, true);

    // ---- King ----
    {
        const Square from = kingSquare(us);
        Bitboard att = kingAttacks(from) & ~own;
        if (capturesOnly) att &= opp;
        for (BitIterator ait(att); ait;) {
            const Square to = ait.next();
            const bool cap = (opp & bit(to)) != 0;
            addMove(from, to, KING, cap ? capturedOn(to) : NONE, NONE,
                    cap ? FLAG_CAPTURE : FLAG_NONE);
        }
        // Castling (only in full move generation)
        if (!capturesOnly && !inCheck(us)) {
            const Square e = (us == WHITE) ? makeSquare(4, 0) : makeSquare(4, 7);
            const Square a = (us == WHITE) ? makeSquare(0, 0) : makeSquare(0, 7);
            const Square h = (us == WHITE) ? makeSquare(7, 0) : makeSquare(7, 7);
            const int kRight = (us == WHITE) ? CASTLE_WK : CASTLE_BK;
            const int qRight = (us == WHITE) ? CASTLE_WQ : CASTLE_BQ;
            if ((castling & kRight) && from == e && (pieces[us][ROOK] & bit(h)) &&
                !(all & (bit(makeSquare(5, rankOf(e))) | bit(makeSquare(6, rankOf(e))))) &&
                !isSquareAttacked(makeSquare(5, rankOf(e)), them) &&
                !isSquareAttacked(makeSquare(6, rankOf(e)), them)) {
                addMove(e, makeSquare(6, rankOf(e)), KING, NONE, NONE, FLAG_CASTLE_K);
            }
            if ((castling & qRight) && from == e && (pieces[us][ROOK] & bit(a)) &&
                !(all & (bit(makeSquare(3, rankOf(e))) | bit(makeSquare(2, rankOf(e))) |
                         bit(makeSquare(1, rankOf(e))))) &&
                !isSquareAttacked(makeSquare(3, rankOf(e)), them) &&
                !isSquareAttacked(makeSquare(2, rankOf(e)), them)) {
                addMove(e, makeSquare(2, rankOf(e)), KING, NONE, NONE, FLAG_CASTLE_Q);
            }
        }
    }
    return n;
}

int Board::generateLegalMoves(Move* moves, bool capturesOnly) {
    Move pseudo[MAX_MOVES];
    const int n = generateMoves(pseudo, capturesOnly);
    int legal = 0;
    for (int i = 0; i < n; ++i) {
        makeMove(pseudo[i]);
        if (!inCheck(opposite(side))) moves[legal++] = pseudo[i];
        unmakeMove();
    }
    return legal;
}

void Board::makeMove(Move m) {
    Undo u;
    u.move = m;
    u.castling = castling;
    u.ep = ep;
    u.halfmove = halfmove;
    u.key = key;

    const Square from = m.from();
    const Square to = m.to();
    const int piece = m.piece();
    const int us = side;
    const int them = opposite(us);

    key ^= zobristSide;
    if (ep != -1 && hasLegalEnPassantCapture()) key ^= zobristEp[fileOf(ep)];
    key ^= zobristCastling[castling];

    halfmove = (piece == PAWN || m.isCapture()) ? 0 : halfmove + 1;

    // Captured piece
    int capPiece = NONE;
    if (m.isEnPassant()) {
        capPiece = PAWN;
        const Square capSq = (us == WHITE) ? to - 8 : to + 8;
        pieces[them][PAWN] &= ~bit(capSq);
        occupied[them] &= ~bit(capSq);
        all &= ~bit(capSq);
        key ^= zobristPiece[them][PAWN][capSq];
    } else if (m.isCapture()) {
        capPiece = m.captured();
        pieces[them][capPiece] &= ~bit(to);
        occupied[them] &= ~bit(to);
        all &= ~bit(to);
        key ^= zobristPiece[them][capPiece][to];
    }
    u.captured = capPiece;

    // Move the piece (promotion replaces the pawn on `to`).
    pieces[us][piece] &= ~bit(from);
    occupied[us] &= ~bit(from);
    all &= ~bit(from);
    key ^= zobristPiece[us][piece][from];
    if (m.isPromotion()) {
        const int promo = m.promotion();
        pieces[us][promo] |= bit(to);
        occupied[us] |= bit(to);
        all |= bit(to);
        key ^= zobristPiece[us][promo][to];
    } else {
        pieces[us][piece] |= bit(to);
        occupied[us] |= bit(to);
        all |= bit(to);
        key ^= zobristPiece[us][piece][to];
    }

    // Castling: move the rook as well.
    if (m.isCastle()) {
        Square rookFrom, rookTo;
        if (m.flags() & FLAG_CASTLE_K) {
            rookFrom = (us == WHITE) ? makeSquare(7, 0) : makeSquare(7, 7);
            rookTo = (us == WHITE) ? makeSquare(5, 0) : makeSquare(5, 7);
        } else {
            rookFrom = (us == WHITE) ? makeSquare(0, 0) : makeSquare(0, 7);
            rookTo = (us == WHITE) ? makeSquare(3, 0) : makeSquare(3, 7);
        }
        pieces[us][ROOK] &= ~bit(rookFrom);
        pieces[us][ROOK] |= bit(rookTo);
        occupied[us] &= ~bit(rookFrom);
        occupied[us] |= bit(rookTo);
        all &= ~bit(rookFrom);
        all |= bit(rookTo);
        key ^= zobristPiece[us][ROOK][rookFrom];
        key ^= zobristPiece[us][ROOK][rookTo];
    }

    // Update castling rights: king move, rook move, or rook capture on a corner.
    if (piece == KING) castling &= (us == WHITE) ? ~(CASTLE_WK | CASTLE_WQ)
                                                 : ~(CASTLE_BK | CASTLE_BQ);
    if (from == makeSquare(7, 0) || to == makeSquare(7, 0)) castling &= ~CASTLE_WK;
    if (from == makeSquare(0, 0) || to == makeSquare(0, 0)) castling &= ~CASTLE_WQ;
    if (from == makeSquare(7, 7) || to == makeSquare(7, 7)) castling &= ~CASTLE_BK;
    if (from == makeSquare(0, 7) || to == makeSquare(0, 7)) castling &= ~CASTLE_BQ;

    // En passant target square. The key includes it only when the new
    // side to move has a legal en passant capture.
    ep = -1;
    if (m.isDoublePush()) ep = (us == WHITE) ? from + 8 : from - 8;
    key ^= zobristCastling[castling];

    if (us == BLACK) fullmove++;
    side = them;
    if (ep != -1 && hasLegalEnPassantCapture()) key ^= zobristEp[fileOf(ep)];

    history.push_back(u);
    gameHistory.push_back(key);
}

void Board::unmakeMove() {
    const Undo u = history.back();
    history.pop_back();
    gameHistory.pop_back();

    const Move m = u.move;
    const Square from = m.from();
    const Square to = m.to();
    const int piece = m.piece();

    side = opposite(side);
    const int us = side;
    const int them = opposite(us);

    castling = u.castling;
    ep = u.ep;
    halfmove = u.halfmove;
    key = u.key;
    if (us == BLACK) fullmove--;

    // Remove the moved piece from `to`, put it back on `from`.
    if (m.isPromotion())
        pieces[us][m.promotion()] &= ~bit(to);
    else
        pieces[us][piece] &= ~bit(to);
    pieces[us][piece] |= bit(from);
    occupied[us] &= ~bit(to);
    occupied[us] |= bit(from);
    all &= ~bit(to);
    all |= bit(from);

    // Restore the captured piece.
    if (m.isEnPassant()) {
        const Square capSq = (us == WHITE) ? to - 8 : to + 8;
        pieces[them][PAWN] |= bit(capSq);
        occupied[them] |= bit(capSq);
        all |= bit(capSq);
    } else if (m.isCapture()) {
        pieces[them][u.captured] |= bit(to);
        occupied[them] |= bit(to);
        all |= bit(to);
    }

    // Castling: move the rook back.
    if (m.isCastle()) {
        Square rookFrom, rookTo;
        if (m.flags() & FLAG_CASTLE_K) {
            rookFrom = (us == WHITE) ? makeSquare(7, 0) : makeSquare(7, 7);
            rookTo = (us == WHITE) ? makeSquare(5, 0) : makeSquare(5, 7);
        } else {
            rookFrom = (us == WHITE) ? makeSquare(0, 0) : makeSquare(0, 7);
            rookTo = (us == WHITE) ? makeSquare(3, 0) : makeSquare(3, 7);
        }
        pieces[us][ROOK] &= ~bit(rookTo);
        pieces[us][ROOK] |= bit(rookFrom);
        occupied[us] &= ~bit(rookTo);
        occupied[us] |= bit(rookFrom);
        all &= ~bit(rookTo);
        all |= bit(rookFrom);
    }
}

void Board::makeNullMove() {
    Undo u;
    u.move = Move{};  // null marker: no from/to square, code == 0
    u.captured = NONE;
    u.castling = castling;
    u.ep = ep;
    u.halfmove = halfmove;
    u.key = key;

    // Only the side to move and a possible en passant target change. Piece
    // placement and castling rights are untouched, so no other key term moves.
    key ^= zobristSide;
    if (ep != -1 && hasLegalEnPassantCapture()) key ^= zobristEp[fileOf(ep)];
    ep = -1;
    // The halfmove clock is deliberately left alone: a null move is not a
    // real move and must never bring the 50-move rule closer.
    if (side == BLACK) fullmove++;
    side = opposite(side);

    history.push_back(u);
    gameHistory.push_back(key);
}

void Board::unmakeNullMove() {
    const Undo u = history.back();
    history.pop_back();
    gameHistory.pop_back();

    side = opposite(side);
    castling = u.castling;
    ep = u.ep;
    halfmove = u.halfmove;
    key = u.key;
    if (side == BLACK) fullmove--;
}

bool Board::parseMove(const std::string& uci, Move& out) {
    if (uci.size() < 4 || uci.size() > 5) return false;
    auto parseSq = [](const std::string& s, size_t pos) -> Square {
        const int f = s[pos] - 'a';
        const int r = s[pos + 1] - '1';
        if (f < 0 || f > 7 || r < 0 || r > 7) return -1;
        return makeSquare(f, r);
    };
    const Square from = parseSq(uci, 0);
    const Square to = parseSq(uci, 2);
    if (from < 0 || to < 0) return false;
    int promo = NONE;
    if (uci.size() == 5) {
        switch (uci[4]) {
            case 'q': promo = QUEEN; break;
            case 'r': promo = ROOK; break;
            case 'b': promo = BISHOP; break;
            case 'n': promo = KNIGHT; break;
            default: return false;
        }
    }
    // Match against pseudo-legal moves, then verify king safety.
    Move pseudo[MAX_MOVES];
    const int n = generateMoves(pseudo);
    for (int i = 0; i < n; ++i) {
        if (pseudo[i].from() == from && pseudo[i].to() == to &&
            pseudo[i].promotion() == promo) {
            makeMove(pseudo[i]);
            const bool legal = !inCheck(opposite(side));
            unmakeMove();
            if (legal) {
                out = pseudo[i];
                return true;
            }
            return false;
        }
    }
    return false;
}

int Board::repetitionCount() const {
    // A repetition requires identical material/pawn structure, so it can
    // only occur within the last `halfmove` plies (since the last pawn
    // move or capture). Scanning further back is wasted work.
    int count = 0;
    int back = 0;
    for (auto it = gameHistory.rbegin(); it != gameHistory.rend() && back <= halfmove;
         ++it, ++back)
        if (*it == key) ++count;
    return count;
}

bool Board::insufficientMaterial() const {
    if (pieces[WHITE][PAWN] | pieces[BLACK][PAWN] | pieces[WHITE][ROOK] |
        pieces[BLACK][ROOK] | pieces[WHITE][QUEEN] | pieces[BLACK][QUEEN])
        return false;
    const int minorsW = popcount(pieces[WHITE][KNIGHT] | pieces[WHITE][BISHOP]);
    const int minorsB = popcount(pieces[BLACK][KNIGHT] | pieces[BLACK][BISHOP]);
    if (minorsW == 0 && minorsB == 0) return true;  // K vs K
    if (minorsW + minorsB <= 1) return true;        // K+minor vs K
    // K+B vs K+B with bishops on the same color complex is dead.
    if (minorsW == 1 && minorsB == 1 && popcount(pieces[WHITE][KNIGHT]) == 0 &&
        popcount(pieces[BLACK][KNIGHT]) == 0) {
        const Square wb = lsb(pieces[WHITE][BISHOP]);
        const Square bb = lsb(pieces[BLACK][BISHOP]);
        if (((fileOf(wb) + rankOf(wb)) & 1) == ((fileOf(bb) + rankOf(bb)) & 1)) return true;
    }
    return false;
}

bool Board::isDraw() const {
    if (halfmove >= 100) return true;
    if (repetitionCount() >= 3) return true;
    if (insufficientMaterial()) return true;
    return false;
}

}  // namespace idk
