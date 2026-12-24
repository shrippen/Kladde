package de.arianw.kladde.sync

import org.junit.Assert.assertEquals
import org.junit.Test
import java.time.Instant

class SessionTransportTest {

    private fun ok(access: String): TokenVault.Answer =
        TokenVault.Answer.Ok(TokenPair(access, Instant.parse("2026-11-02T12:00:00Z"), "r"))

    @Test
    fun aRefusedAccessTokenIsRenewedOnceAndTheBatchRepeated() {
        // The app renewed the session meanwhile: the job's a1 is gone, the vault has a2.
        val asked = mutableListOf<String?>()
        val sent = mutableListOf<String>()
        val transport = SessionTransport(
            { stale -> asked += stale; ok(if (stale == null) "a1" else "a2") },
            { access, _, _, _ -> sent += access; Response(if (access == "a1") 401 else 200, "") },
            { Response(200, "") },
            { access, _ -> sent += access; Response(if (access == "a1") 401 else 200, "") },
        )
        assertEquals(200, transport.postBatch(Target.MEASUREMENTS, "{}", "k").status)
        assertEquals(listOf(null, "a1"), asked)
        assertEquals(listOf("a1", "a2"), sent)

        assertEquals(200, transport.get("/api/measurements").status)
        assertEquals(listOf("a1", "a2", "a1", "a2"), sent)
    }

    @Test
    fun aSecond401StopsTheUpload() {
        val transport = SessionTransport({ stale -> ok(if (stale == null) "a1" else "a2") }, { _, _, _, _ -> Response(401, "") }, { Response(200, "") }, { _, _ -> error("not asked") })
        assertEquals(401, transport.postBatch(Target.MEASUREMENTS, "{}", "k").status)
    }

    @Test
    fun anEndedSessionIsAnAuthFailureAndNoAnswerIsRetried() {
        val refused = SessionTransport({ TokenVault.Answer.Refused(Response(401, "")) }, { _, _, _, _ -> error("not sent") }, { Response(200, "") }, { _, _ -> error("not asked") })
        assertEquals(401, refused.postBatch(Target.MEASUREMENTS, "{}", "k").status)
        val offline = SessionTransport({ TokenVault.Answer.Unavailable(Response(503, "")) }, { _, _, _, _ -> error("not sent") }, { Response(200, "") }, { _, _ -> error("not asked") })
        assertEquals(0, offline.postBatch(Target.MEASUREMENTS, "{}", "k").status)
    }
}
