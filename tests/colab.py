"""No network or Colab account needed to check the training client."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import colab_reader as colab


def response(obj):
    return SimpleNamespace(status_code=200, content=json.dumps(obj).encode(), headers={})


class ColabTests(unittest.TestCase):
    def test_stream(self):
        stream = (b': keepalive\r\n\r\ndata: {"method":"notifications/progress"}\r\n\r\n'
                  b'event: message\r\ndata: {"id":"matching","result":{"structuredContent":{}}}\r\n\r\n')
        r = SimpleNamespace(headers={'Content-Type':'text/event-stream; charset=utf-8'}, content=stream)
        self.assertEqual(colab.decode(r, 'matching')['id'], 'matching')
        with self.assertRaises(RuntimeError):
            colab.decode(r, 'other')

    @patch('colab_reader.time.sleep')
    def test_reattach(self, wait):
        client = Mock()
        client.post.side_effect = [
            response({'error':{'message':'DEADLINE_EXCEEDED'}}),
            response({'result':{'structuredContent':{'stdout':'ok'}}})]
        colab.run(client, 'runtimes/a/sessions/test', 'print(1)')
        first, second = client.post.call_args_list
        self.assertEqual(first, second)
        args = first.kwargs['json']['params']['arguments']
        self.assertIn('executionId', args)
        self.assertNotIn('runtime', args)
        wait.assert_called_once()

    def test_session_scope(self):
        client = Mock()
        calls = []
        def post(url, json, **kwargs):
            self.assertEqual(url, colab.MCP)
            tool, args = json['params']['name'], json['params']['arguments']
            calls.append(tool)
            result = {'get_subscription':{'tier':'SUBSCRIPTION_TIER_FREE'},
                      'list_runtimes':{'runtimes':[{'runtimeSpec':colab.CPU,'name':'runtimes/a'}]},
                      'list_runtime_specs':{'runtimeSpecs':[]},
                      'create_session':{'name':'runtimes/a/sessions/test'},
                      'execute_code':{'executionError':{'name':'Example'}},
                      'delete_session':{}}[tool]
            if tool == 'delete_session':
                self.assertEqual(args, {'name':'runtimes/a/sessions/test'})
            return response({'result':{'structuredContent':result}})
        client.post.side_effect = post
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaisesRegex(RuntimeError, 'execution failed'):
                colab.train(client, Path(temp))
        self.assertEqual(calls[-1], 'delete_session')
        self.assertNotIn('delete_runtime', calls)
        self.assertNotIn('create_runtime', calls)


if __name__ == '__main__':
    unittest.main()
