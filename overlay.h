// SPDX-License-Identifier: GPL-3.0-only
#define VP_ID "900001"
#define VP_NAME "Related Tracks"
static const char fixture[]=
 "SELECT CASE WHEN NOT EXISTS(SELECT 1 FROM main.content) THEN 1"
 " WHEN EXISTS(SELECT 1 FROM main.content LIMIT 1 OFFSET 20000) THEN 2"
 " WHEN EXISTS(SELECT 1 FROM main.playlist WHERE name='" VP_NAME "' COLLATE NOCASE) THEN 3"
 " WHEN EXISTS(SELECT 1 FROM main.playlist WHERE playlist_id=" VP_ID ")"
 " OR EXISTS(SELECT 1 FROM main.playlist_content WHERE playlist_id=" VP_ID ") THEN 4"
 " ELSE 0 END;";
// One uncorrelated scalar per statement snapshots twenty fixed-width numeric
// IDs. Join back to content to exclude missing tracks and zero padding.
static const char overlay_rows[]=
 "CREATE TEMP VIEW playlist_content AS "
 "SELECT playlist_id,content_id,sequenceNo FROM main.playlist_content"
 " UNION ALL SELECT " VP_ID ",c.content_id,n FROM"
 " (SELECT a+b AS n FROM (SELECT 1 a UNION ALL SELECT 2 UNION ALL SELECT 3 UNION ALL SELECT 4 UNION ALL SELECT 5)"
 " CROSS JOIN (SELECT 0 b UNION ALL SELECT 5 UNION ALL SELECT 10 UNION ALL SELECT 15))"
 " JOIN main.content c ON c.content_id=CAST(substr((SELECT rt_ids()),10*n-9,10) AS INTEGER)"
 " WHERE c.content_id>0;";
static const char overlay_list[]=
 "CREATE TEMP VIEW playlist AS "
 "SELECT playlist_id,sequenceNo,name,image_id,attribute,playlist_id_parent FROM main.playlist"
 " UNION ALL SELECT " VP_ID ",0,'" VP_NAME "',0,0,0;";
