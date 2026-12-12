from unittest.mock import patch, MagicMock
import general_reply as g
assert g.general_reply('Who are you?') == g.IDENTITY
assert 'CHEYON' in g.general_reply('What is your name?')
assert not g.acceptable('What is Bluetooth?', 'What is Bluetooth?')
assert not g.acceptable('Who are you?', 'I am Qwen, a voice assistant.')
assert g.acceptable('What is Bluetooth?', 'A short-range wireless communication technology.')
with patch.object(g.requests, 'Session') as s:
    session=s.return_value.__enter__.return_value
    def reply(t):
        r=MagicMock();r.json.return_value={'response':t};return r
    session.post.side_effect=[reply('What is Bluetooth?'),reply('A short-range wireless technology.')]
    assert g.general_reply('What is Bluetooth?') == 'A short-range wireless technology.'
    assert session.post.call_count == 2
    session.post.side_effect=[reply('What is Bluetooth?'),reply('What is Bluetooth?')]
    assert 'different way' in g.general_reply('What is Bluetooth?')
    session.post.side_effect=RuntimeError('mock offline')
    assert 'temporarily unavailable' in g.general_reply('What is Bluetooth?')
print('V65 AI mocked tests passed')
