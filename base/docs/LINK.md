# Several consoles

`link.hpp` connects the menu with the same menu on up to three other consoles, at home or over the internet. Each one
sends its newest message about 30 times per second. The loader has the connection, as the game itself may not use the network like
that, and the core reads and writes the `LinkBox` in the shared block.

There is no server in between. The guests only talk to the host, who passes on what each one says to the others. The host has UDP port 8116 open, and a guest needs the host's address and code. At home
that is all. Over the internet, the host's router has to send that port to the console. This does not work when the
provider shares one address among several customers (CGNAT).

`tools/coop_friend.py` plays the other consoles on a computer.

## Packets

All numbers are little-endian. A packet has a header of 32 bytes, up to 1024 bytes of content, and a signature of 8.

| Bytes | Field | |
|---|---|---|
| 4 | `magic` | `LDUO` |
| 1 | `protocol` | 1 |
| 1 | `kind` | see below |
| 1 | `sender` | 0 for the host, 1 for the guest |
| 1 | `player` | whose message it is: 0 for the host, 1 to 3 for the guests |
| 8 | `session` | |
| 4 | `number` | goes up in a session; what comes later than a newer one of the same player is dropped |
| 4 | `sentAt` | milliseconds on the sender's clock |
| 4 | `echo` | the other clock as it is now, to measure the delay, or 0; also 0 in what is passed on |
| 2 | `size` | of the content |
| 1 | `players` | from the host: a bit for each player who is there |
| 1 | `receiver` | from the host: which player the receiver is |

| Kind | From | Session | Content |
|---|---|---|---|
| 1 `Hello` | guest | a random number of the guest | the versions of the game and the menu, 16 bytes each, and 8 random ones that stay the same while the menu runs |
| 2 `Welcome` | host | the same | a random number of the host |
| 3 `Refuse` | host | the same | a `LinkStatus`: the versions are not the same, or there are three guests already |
| 4 `State` | both | the number of the host | a message of the menu, or nothing |
| 5 `Bye` | both | the number of the host | nothing |

- The signature is SipHash-2-4 of all bytes before it. `Hello`, `Welcome` and `Refuse` use a key made from the code, and
  the others one made from the code and both random numbers. So a packet of another connection does not fit.
- What is not signed right gets no answer. Nothing is encrypted.
- A `Hello` changes nothing yet. A guest gets the first free place with their first `State`, or their old one when it is
  the same console again.
- A guest speaks only for themselves: the host does not look at the `player` in their packets.
- After 5 seconds without a packet the other one counts as gone, and the guest calls again.
- What arrives still comes from other consoles. Look at the values before you use them.
