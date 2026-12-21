"""Run the overlay SQL against a disposable library opened read-only."""
import sqlite3, tempfile, hashlib, subprocess, pathlib, re
root=pathlib.Path(__file__).resolve().parent
src=subprocess.check_output(['cc','-E','-P','overlay.h'],cwd=root,text=True)
def statement(k):
    return ''.join(re.findall(r'"(.*?)"',src.split(k+'[]=')[1].split('";')[0]+'"'))
with tempfile.TemporaryDirectory() as folder:
    p=pathlib.Path(folder)/'fixture.db'
    db=sqlite3.connect(p)
    db.executescript("""
    CREATE TABLE playlist(playlist_id,sequenceNo,name,image_id,attribute,playlist_id_parent);
    CREATE TABLE playlist_content(playlist_id,content_id,sequenceNo);
    CREATE TABLE content(content_id);
    INSERT INTO playlist VALUES (1,1,'Original',0,0,0);
    INSERT INTO playlist_content VALUES (1,99,1);
    """)
    db.executemany('INSERT INTO content VALUES(?)',[(i,) for i in range(1,5841)])
    db.commit()
    db.close()
    before=hashlib.sha256(p.read_bytes()).digest()
    db=sqlite3.connect(p.as_uri()+'?mode=ro',uri=True)
    assert db.execute(statement("fixture")).fetchone()
    db.executescript(statement("overlay_rows")+statement("overlay_list"))
    assert db.execute('select name from playlist order by sequenceNo').fetchall()==[('Related Tracks',),('Original',)]
    batches=[list(range(n,0,-1)) for n in range(21)]+[[],[90,238,133,193,91],[13,92],[45],[238,133,90,193,91]]
    calls=[]
    def current():
        calls.append(1)
        return ''.join(f'{i:010d}' for i in batch+[0]*(20-len(batch)))
    db.create_function('rt_ids',0,current)
    for batch in batches*12:
        calls.clear()
        ids=[row[0] for row in db.execute('select content_id from playlist_content where playlist_id=900001 order by sequenceNo')]
        assert ids==batch and calls==[1], (ids,calls)
        assert db.execute('select count(*) from playlist_content where playlist_id=1').fetchone()==(1,)
    assert db.execute('select * from main.playlist_content').fetchall()==[(1,99,1)]
    db.close()
    assert hashlib.sha256(p.read_bytes()).digest()==before
    db=sqlite3.connect(p.as_uri()+'?mode=ro',uri=True)
    assert db.execute('select name from playlist').fetchall()==[('Original',)]
    print('Read-only fixture passed')
    db.close()
    # Use a writable scratch DB to distinguish view protection from read-only open.
    db=sqlite3.connect(p)
    def reason():
        return db.execute(statement("fixture")).fetchone()[0]
    assert reason()==0
    db.execute("DELETE FROM content")
    assert reason()==1
    db.executemany('INSERT INTO content VALUES(?)',[(i,) for i in range(1,20001)])
    assert reason()==0
    db.execute("INSERT INTO content VALUES(20001)")
    assert reason()==2
    db.rollback()
    for sql,code in [("UPDATE playlist SET name='reLATED TRACKS'",3),
                     ("UPDATE playlist SET playlist_id=900001",4),
                     ("UPDATE playlist_content SET playlist_id=900001",4)]:
        db.execute(sql)
        assert reason()==code
        db.rollback()
    assert reason()==0
    db.create_function('rt_ids',0,current)
    db.executescript(statement("overlay_rows")+statement("overlay_list"))
    for sql in ["DELETE FROM playlist","UPDATE playlist SET name='x'",
                "INSERT INTO playlist_content VALUES(900001,20,1)","DELETE FROM playlist_content"]:
        try:
            db.execute(sql)
        except sqlite3.OperationalError as error:
            assert 'view' in str(error)
        else:
            raise AssertionError(sql)
    assert db.execute('select * from main.playlist_content').fetchall()==[(1,99,1)]
    assert db.execute('select name from main.playlist').fetchall()==[('Original',)]
    db.close()
    print('Empty, capacity, name and ID conflicts, read-only view edits passed')
