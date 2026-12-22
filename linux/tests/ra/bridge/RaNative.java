// RaNative.kt of the app in Java, and a session that uses all of it. It prints
// everything that comes out, so that two versions of ra_client.c can be compared.
package com.seedlessds.app.ra;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayDeque;
import java.util.Arrays;

public class RaNative {
    native boolean raInit();
    native void raSetHost(String host);
    native void raLoginPassword(String user, String pass);
    native void raLoginToken(String user, String token);
    native void raServerResponse(long handle, int status, byte[] body);
    native void raLoadGame(int consoleId, String path);
    native void raLoadGameFd(int consoleId, int fd);
    native void raLoadGameHash(String hash);
    native void raUnloadGame();
    native void raDoFrame();
    native void raReset();
    native void raIdle();
    native void raLogout();
    native void raSetToggles(boolean spectator, boolean unofficial, boolean encore);
    native String raGetToken();
    native String raGetUsername();
    native int raGetScore();
    native int raGetHardcoreScore();
    native String raRichPresence();
    native String raUserAvatar();
    native String raUserAgentClause();
    native String raGameSummary();
    native String[] raAchievementList(int category, int grouping);
    native boolean raHasLeaderboards();
    native String[] raLeaderboardList(int grouping);
    native void raFetchLbEntries(int lbId, int count, boolean aroundUser, int nonce);
    native byte[] raSerializeProgress();
    native boolean raDeserializeProgress(byte[] data);
    native void poke(int address, int value);
    native int openFile(String path);

    record Call(long handle, String url, String post) { }
    static final ArrayDeque<Call> calls = new ArrayDeque<>();
    static Path answers;
    static boolean online = true;

    static void say(String what, Object... values) { System.out.println(what + " " + Arrays.deepToString(values)); }

    static void doServerCall(long handle, String url, String post, String type) {
        say("serverCall", url, post, type);
        calls.add(new Call(handle, url, post));
    }
    static void onLoginResult(int result, String error) { say("login", result, error); }
    static void onRomHash(long generation, String hash) { say("romHash", generation, hash); }
    static void onLoadResult(int result, String error) { say("load", result, error); }
    static void onEvent(int type, int id, int points, String title, String description, String badge) {
        say("event", type, id, points, title, description, badge);
    }
    static void onLbEvent(int type, int id, int tracker, int rank, int total, String title, String value, String best) {
        say("lbEvent", type, id, tracker, rank, total, title, value, best);
    }
    static void onLbEntries(int nonce, int result, int user, int total, String[] entries, String error) {
        say("lbEntries", nonce, result, user, total, entries, error);
    }

    void answer() throws Exception {
        while (!calls.isEmpty()) {
            Call call = calls.remove();
            String kind = call.post.replaceFirst("^r=([a-z0-9]*).*", "$1");
            if (call.post.contains("p=wrong") || call.post.contains("m=ffff"))
                kind = "refused";
            Path file = answers.resolve(kind + ".json");
            if (!online)
                raServerResponse(call.handle, 0, null);
            else
                raServerResponse(call.handle, kind.equals("refused") ? 401 : 200, Files.readAllBytes(file));
            if (!online)
                break; // the first of an unlock is sent again at once
        }
    }

    void look(String when) {
        say("-- " + when);
        say("user", raGetUsername(), raGetToken(), raGetScore(), raGetHardcoreScore(), raUserAvatar(), raUserAgentClause());
        say("game", raGameSummary(), raRichPresence(), raHasLeaderboards());
        for (int category : new int[] { 1, 2, 3 })
            for (int grouping : new int[] { 0, 1 })
                say("achievements", category, grouping, raAchievementList(category, grouping));
        for (int grouping : new int[] { 0, 1 })
            say("leaderboards", grouping, raLeaderboardList(grouping));
        byte[] progress = raSerializeProgress();
        say("progress", progress == null ? null : Arrays.toString(progress));
    }

    void frames(int count) throws Exception {
        for (int i = 0; i < count; i++) {
            raDoFrame();
            answer();
        }
    }

    void session(String game) throws Exception {
        look("nothing yet"); // before raInit(), as a late call of the app may be
        raIdle();
        raDoFrame();
        raReset();
        raLogout();
        raUnloadGame();
        say("deserialize", raDeserializeProgress(new byte[8]), raDeserializeProgress(null));
        say("init", raInit(), raInit());
        raSetHost("http://127.0.0.1:1");
        raSetToggles(false, false, false);
        look("nobody");
        raLoginPassword("Kim", "wrong");
        answer();
        raLoginPassword("Kim", "right one & more");
        answer();
        raLogout();
        raLoginToken("Kim", "TOKEN0123456789ab");
        answer();
        look("signed in");
        raLoadGameHash("ffffffffffffffffffffffffffffffff");
        answer();
        raLoadGame(18, game + ".missing");
        answer();
        raLoadGame(18, game);
        answer();
        look("by path");
        raUnloadGame();
        raLoadGameFd(18, openFile(game));
        answer();
        look("by descriptor");
        frames(3);
        poke(0x11, 1); // a challenge
        frames(2);
        poke(0x11, 0);
        frames(1);
        poke(0x14, 1); // four of ten
        frames(4);
        byte[] saved = raSerializeProgress();
        frames(4);
        look("in the game");
        say("deserialize", raDeserializeProgress(saved));
        look("a state");
        say("deserialize", raDeserializeProgress(new byte[] { 1, 2, 3 }), raDeserializeProgress(null));
        look("no state");
        raReset();
        poke(0x14, 0);
        frames(3);
        online = false;
        poke(0x10, 1); // an unlock without a server
        frames(2);
        online = true;
        for (int i = 0; i < 40; i++) {
            Thread.sleep(100);
            raIdle();
            answer();
        }
        look("unlocked");
        poke(0x12, 1);
        poke(0x11, 1);
        poke(0x14, 1);
        frames(12);
        look("all of them");
        raFetchLbEntries(21, 25, false, 7);
        raFetchLbEntries(21, 25, true, 8);
        raFetchLbEntries(99, 25, true, 9);
        answer();
        online = false;
        raFetchLbEntries(21, 25, false, 10);
        answer();
        online = true;
        raSetToggles(true, true, true);
        raUnloadGame();
        raLoadGameHash("00000000000000000000000000000000");
        answer();
        poke(0x10, 0);
        frames(3);
        poke(0x10, 1);
        frames(2); // spectators send nothing
        look("other switches");
        raLogout();
        look("the end");
        raSetHost(null);
        raLoginToken("Kim", "x");
        answer();
    }

    public static void main(String[] arguments) throws Exception {
        System.load(arguments[0]);
        answers = Path.of(arguments[1]);
        new RaNative().session(arguments[2]);
    }
}
