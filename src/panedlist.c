/*
 * panedlist.c
 *
 * Copyright 2013-2021 AmatCoder
 *
 * This file is part of Mednaffe.
 *
 * Mednaffe is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Mednaffe is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Mednaffe; if not, see <http://www.gnu.org/licenses/>.
 *
 *
 */


#include <string.h>
#include "widgets/marshallers.h"
#include "panedlist.h"
#include "panedimage.h"


typedef struct _PanedListClass PanedListClass;
typedef struct _PanedListPrivate PanedListPrivate;

struct _PanedListClass {
  GtkPanedClass parent_class;
};

struct _PanedListPrivate {
  gulong handler_id;
  gchar* selected;
  gchar* selected_display;
  gchar* filters;
  gboolean filters_header;
  GtkTreeView* treeview;
  GtkTreeViewColumn* games_column;
  GtkTreeSelection* games_selection;
  GtkListStore* games_store;
  GtkCellRenderer* renderer;
  PanedImage* panedimage;
  gboolean showing_screens;
  gboolean favorites_mode;
  PanedListFavoriteCheck favorite_check;
  gpointer favorite_check_data;
  gchar* screenshot_path_a;
  gchar* screenshot_path_b;
};


enum  {
  PANED_LIST_FILLED_SIGNAL,
  PANED_LIST_MOUSE_RELEASED_SIGNAL,
  PANED_LIST_ITEM_SELECTED_SIGNAL,
  PANED_LIST_LAUNCHED_SIGNAL,
  PANED_LIST_FOCUS_SIGNAL,
  PANED_LIST_FAVORITE_ADD_SIGNAL,
  PANED_LIST_FAVORITE_REMOVE_SIGNAL,
  PANED_LIST_NUM_SIGNALS
};

static guint paned_list_signals[PANED_LIST_NUM_SIGNALS] = {0};


G_DEFINE_TYPE_WITH_PRIVATE (PanedList, paned_list, GTK_TYPE_PANED);


static void
paned_list_selection_changed (GtkTreeSelection* _sender,
                              gpointer self)
{
  GtkTreeModel* model;
  GtkTreeIter iter;

  g_return_if_fail (self != NULL);

  PanedList* pl = self;
  PanedListPrivate* priv = paned_list_get_instance_private (pl);

  gboolean valid = gtk_tree_selection_get_selected (priv->games_selection, &model, &iter);

  if (valid)
  {
    gchar* str;
    gchar* str2;
    gchar* str3;

    gtk_tree_model_get ((GtkTreeModel*) priv->games_store, &iter, 0, &str, 1, &str2, 2, &str3, -1);

    g_free (priv->selected);
    priv->selected = str3;

    g_free (priv->selected_display);
    priv->selected_display = str2;

    paned_image_set_images (priv->panedimage, priv->selected_display);

    g_signal_emit (pl, paned_list_signals[PANED_LIST_ITEM_SELECTED_SIGNAL], 0, str);
    g_free (str);
  }
  else
  {
    g_free (priv->selected);
    priv->selected = NULL;

    g_free (priv->selected_display);
    priv->selected_display = NULL;

    paned_image_clear (priv->panedimage);
  }
}


void
paned_list_selection_nav (PanedList* self, gint direction, GtkMovementStep step)
{
  g_return_if_fail (self != NULL);

  PanedList* pl = self;
  PanedListPrivate* priv = paned_list_get_instance_private (pl);

  gboolean b;
  g_signal_emit_by_name (priv->treeview, "move-cursor", step, direction ,&b);

/*
  GtkTreeModel* model;
  GtkTreeIter iter;
  gboolean valid = gtk_tree_selection_get_selected (priv->games_selection, &model, &iter);

  if (valid)
  {
    gtk_tree_selection_select_iter (priv->games_selection, &iter);

    GtkTreePath *path = gtk_tree_model_get_path (model, &iter);
    gtk_tree_view_scroll_to_cell (priv->treeview,
                              path,
                              priv->games_column,
                              TRUE,
                              0.5,
                              0.0);

    gtk_tree_path_free (path);
  }
*/

}


static void
paned_list_row_double_clicked (GtkTreeView* sender,
                               GtkTreePath* path,
                               GtkTreeViewColumn* column,
                               gpointer self)
{
  g_return_if_fail (self != NULL);

  PanedList* pl = self;
  PanedListPrivate* priv = paned_list_get_instance_private (pl);

  if (priv->selected != NULL)
    g_signal_emit (pl, paned_list_signals[PANED_LIST_LAUNCHED_SIGNAL], 0, priv->selected);
}


static gboolean
paned_list_key_press (GtkWidget* sender,
                      GdkEventKey* event,
                      gpointer self)
{
  g_return_val_if_fail (self != NULL, FALSE);
  g_return_val_if_fail (event != NULL, FALSE);

  PanedList* pl = self;
  PanedListPrivate* priv = paned_list_get_instance_private (pl);

  if ((event->keyval == GDK_KEY_Return) || (event->keyval == GDK_KEY_KP_Enter))
  {
    if ((priv->selected != NULL) && (priv->selected[0] != '\0'))
      g_signal_emit (pl, paned_list_signals[PANED_LIST_LAUNCHED_SIGNAL], 0, priv->selected);

    return TRUE;
  }

  return FALSE;
}


static gboolean
paned_list_match_filters (const gchar* file,
                          GSList* filters)
{
  gboolean b = FALSE;

  if (filters != NULL)
  {
    GSList* item_it = NULL;
    for (item_it = filters; item_it != NULL; item_it = item_it->next)
    {
      GPatternSpec* item = (GPatternSpec*) item_it->data;

      if (g_pattern_match (item, strlen (file), file, NULL))
      {
        b = TRUE;
        break;
      }
    }
  }
  else
    b = TRUE;

  return b;
}


static gchar*
paned_list_hide_ext (const gchar* file)
{
  gchar* s;
  gchar* e;

  e = g_strrstr (file, ".");

  if (e != NULL)
  {
    gint z = e - file;
    s = g_strndup (file, z);
  }
  else
    s = g_strdup (file);

  return s;
}


static guint
paned_list_scan_dir (PanedList* self,
                     const gchar* path,
                     GSList* filters,
                     gboolean recursive,
                     gint depth)
{
  g_return_val_if_fail (self != NULL, 0);
  g_return_val_if_fail (path != NULL, 0);

  /* Stop a loop made by a symlink or a junction. */
  if (depth > 64)
    return 0;

  PanedListPrivate* priv = paned_list_get_instance_private (self);

  guint i = 0;
  GDir* dir = g_dir_open (path, 0, NULL);

  if (dir == NULL)
    return i;

  while (TRUE)
  {
    const gchar* name = g_dir_read_name (dir);

    if (name == NULL)
      break;

    gchar* path2 = g_build_filename (path, name, NULL);

    if (g_file_test (path2, G_FILE_TEST_IS_REGULAR))
    {
      if (paned_list_match_filters (name, filters))
      {
        GtkTreeIter iter;
        gchar* s = paned_list_hide_ext (name);

        gtk_list_store_append (priv->games_store, &iter);
        gtk_list_store_set (priv->games_store, &iter, 0, name, 1, s, 2, path2, -1);
        i++;
        g_free (s);
      }
    }

    if ((g_file_test (path2, G_FILE_TEST_IS_DIR)) && (recursive))
      i += paned_list_scan_dir (self, path2, filters, recursive, depth + 1);

    g_free (path2);
  }

  g_dir_close (dir);

  return i;
}


static void
select_first (PanedList* self, gboolean grab_focus)
{
  g_return_if_fail (self != NULL);

  GtkTreeIter iter;
  PanedListPrivate* priv = paned_list_get_instance_private (self);

  if (gtk_tree_model_get_iter_first ((GtkTreeModel*) priv->games_store, &iter))
    gtk_tree_selection_select_iter (priv->games_selection, &iter);

  if (grab_focus)
    gtk_widget_grab_focus ((GtkWidget*) priv->treeview);
}


void
paned_list_show_screens (PanedList* self, gboolean b)
{
  g_return_if_fail (self != NULL);

  PanedListPrivate* priv = paned_list_get_instance_private (self);

  gtk_widget_set_visible ((GtkWidget*)priv->panedimage, b);
  priv->showing_screens = b;

  if ((b) && (priv->selected_display != NULL))
    paned_image_set_images (priv->panedimage, priv->selected_display);
}


void
paned_list_request_launch (PanedList* self)
{
  g_return_if_fail (self != NULL);

  PanedListPrivate* priv = paned_list_get_instance_private (self);

  if ((priv->selected != NULL) && (priv->selected[0] != '\0'))
    g_signal_emit (self, paned_list_signals[PANED_LIST_LAUNCHED_SIGNAL], 0, priv->selected);
}


void
paned_list_show_filters (PanedList* self,
                         gboolean b)
{
  g_return_if_fail (self != NULL);

  PanedListPrivate* priv = paned_list_get_instance_private(self);

  priv->filters_header = b;

  if ((b) && (g_strcmp0 (priv->filters, "") != 0))
  {
    gchar* title = g_strconcat ("Games (", priv->filters,")", NULL);
    gtk_tree_view_column_set_title (priv->games_column, title);
    g_free (title);
  }
  else
    gtk_tree_view_column_set_title (priv->games_column, "Games");
}


static void
paned_list_set_position (PanedList* self,
                         const gchar* path_img_a,
                         const gchar* path_img_b,
                         gint vpos,
                         gint hpos)
{
  PanedListPrivate* priv = paned_list_get_instance_private (self);

  GtkAllocation alloc;
  gtk_widget_get_allocation ((GtkWidget*) self, &alloc);

  if ((path_img_a[0] != '\0') || (path_img_b[0] != '\0'))
  {
    if ((alloc.width > 1) && (vpos == 0))
      vpos = alloc.width / 2;

    if ((alloc.height > 1) && (hpos == 0))
      hpos = alloc.height / 2;

    gtk_paned_set_position ((GtkPaned*) self, (alloc.width - vpos));
    gtk_paned_set_position ((GtkPaned*) priv->panedimage, (alloc.height - hpos));

    gtk_container_check_resize ((GtkContainer*) priv->panedimage);
  }
}


static GSList*
paned_list_get_filters (PanedList* self)
{
  PanedListPrivate* priv = paned_list_get_instance_private (self);

  gchar** lines;
  GSList* list = NULL;

  lines = g_strsplit (priv->filters, " ", 0);

  if (lines[0])
  {
    gint i = 0;
    GPatternSpec* spec;

    while (TRUE)
    {
      const gchar* str = lines[i];

      if (str)
      {
        spec = g_pattern_spec_new (str);
        list = g_slist_append (list, spec);
      }
      else
        break;

    i++;
    }
  }

  g_strfreev (lines);

  return list;
}


void
paned_list_fill_list (PanedList* self,
                      GtkComboBox* combo,
                      GtkTreeIter* iter)
{
  gchar* path;
  gchar* path_img_a;
  gchar* path_img_b;
  gboolean recursive;
  gboolean hidden;
  gint vpos;
  gint hpos;

  g_return_if_fail (self != NULL);
  g_return_if_fail (combo != NULL);

  PanedListPrivate* priv = paned_list_get_instance_private (self);

  GtkTreeModel* store = gtk_combo_box_get_model (combo);

  if (iter == NULL)
  {
    paned_list_show_filters (self, FALSE);
    gtk_widget_set_visible ((GtkWidget*)priv->panedimage, FALSE);

    g_signal_handler_block (priv->games_selection, priv->handler_id);
    gtk_list_store_clear (priv->games_store);
    g_signal_handler_unblock (priv->games_selection, priv->handler_id);

    g_free (priv->selected);
    priv->selected = NULL;

    g_free (priv->selected_display);
    priv->selected_display = NULL;

    paned_image_clear (priv->panedimage);

    g_signal_emit (self, paned_list_signals[PANED_LIST_FILLED_SIGNAL], 0, 0);
    return;
  }

  g_signal_handler_block (priv->games_selection, priv->handler_id);

  gtk_tree_sortable_set_sort_column_id (GTK_TREE_SORTABLE (priv->games_store),
                                        GTK_TREE_SORTABLE_UNSORTED_SORT_COLUMN_ID,
                                        GTK_SORT_ASCENDING);

  gtk_list_store_clear (priv->games_store);

  g_free (priv->selected);
  priv->selected = NULL;

  g_free (priv->selected_display);
  priv->selected_display = NULL;

  paned_image_clear (priv->panedimage);

  g_free (priv->filters);

  gtk_tree_model_get (store, iter, 0, &path,
                                   1, &recursive,
                                   2, &hidden,
                                   3, &priv->filters,
                                   4, &path_img_a,
                                   5, &path_img_b,
                                   6, &vpos,
                                   7, &hpos,
                                   -1);

  if (hidden)
    gtk_tree_view_column_set_attributes (priv->games_column, priv->renderer, "text", 1, NULL);
  else
    gtk_tree_view_column_set_attributes (priv->games_column, priv->renderer, "text", 0, NULL);

  GSList* list = paned_list_get_filters (self);
  paned_image_set_paths (priv->panedimage, path_img_a, path_img_b);

  g_free (priv->screenshot_path_a);
  priv->screenshot_path_a = g_strdup (path_img_a);

  g_free (priv->screenshot_path_b);
  priv->screenshot_path_b = g_strdup (path_img_b);

  guint i = paned_list_scan_dir (self, path, list, recursive, 0);
  g_signal_emit (self, paned_list_signals[PANED_LIST_FILLED_SIGNAL], 0, i);

  g_slist_free_full (list, (GDestroyNotify) g_pattern_spec_free);
  paned_list_show_filters (self, priv->filters_header);

  gtk_tree_sortable_set_sort_column_id (GTK_TREE_SORTABLE (priv->games_store), 0, GTK_SORT_ASCENDING);
  g_signal_handler_unblock (priv->games_selection, priv->handler_id);

  select_first (self, TRUE);

  paned_list_set_position (self, path_img_a, path_img_b, vpos, hpos);

  if ((path_img_a[0] != '\0') || (path_img_b[0] != '\0'))
    paned_list_show_screens (self, priv->showing_screens);

  g_free (path_img_b);
  g_free (path_img_a);
  g_free (path);
}


void
paned_list_fill_favorites (PanedList* self,
                           gchar** paths,
                           gsize length,
                           gboolean select)
{
  g_return_if_fail (self != NULL);

  PanedListPrivate* priv = paned_list_get_instance_private (self);

  gchar* keep = g_strdup (priv->selected);

  g_signal_handler_block (priv->games_selection, priv->handler_id);

  gtk_tree_sortable_set_sort_column_id (GTK_TREE_SORTABLE (priv->games_store),
                                        GTK_TREE_SORTABLE_UNSORTED_SORT_COLUMN_ID,
                                        GTK_SORT_ASCENDING);

  gtk_list_store_clear (priv->games_store);

  g_free (priv->selected);
  priv->selected = NULL;

  g_free (priv->selected_display);
  priv->selected_display = NULL;

  paned_image_clear (priv->panedimage);

  guint n_items = 0;

  if (paths != NULL)
  {
    for (gsize i = 0; i < length; i++)
    {
      if ((paths[i] == NULL) || (paths[i][0] == '\0'))
        continue;

      GtkTreeIter iter;
      gchar* name = g_path_get_basename (paths[i]);
      gchar* display = paned_list_hide_ext (name);

      gtk_list_store_append (priv->games_store, &iter);
      gtk_list_store_set (priv->games_store, &iter, 0, name, 1, display, 2, paths[i], -1);
      n_items++;

      g_free (display);
      g_free (name);
    }
  }

  gtk_tree_view_column_set_attributes (priv->games_column, priv->renderer, "text", 1, NULL);

  gtk_tree_sortable_set_sort_column_id (GTK_TREE_SORTABLE (priv->games_store), 0, GTK_SORT_ASCENDING);

  g_signal_handler_unblock (priv->games_selection, priv->handler_id);

  g_signal_emit (self, paned_list_signals[PANED_LIST_FILLED_SIGNAL], 0, n_items);

  const gchar* path_a = (priv->screenshot_path_a != NULL) ? priv->screenshot_path_a : "";
  const gchar* path_b = (priv->screenshot_path_b != NULL) ? priv->screenshot_path_b : "";

  paned_image_set_paths (priv->panedimage, path_a, path_b);

  gboolean found = FALSE;

  if ((select) && (keep != NULL))
  {
    GtkTreeIter iter;
    gboolean valid = gtk_tree_model_get_iter_first ((GtkTreeModel*) priv->games_store, &iter);

    while (valid)
    {
      gchar* file = NULL;
      gtk_tree_model_get ((GtkTreeModel*) priv->games_store, &iter, 2, &file, -1);

      if (g_strcmp0 (file, keep) == 0)
      {
        gtk_tree_selection_select_iter (priv->games_selection, &iter);
        gtk_widget_grab_focus ((GtkWidget*) priv->treeview);
        found = TRUE;
        g_free (file);
        break;
      }

      g_free (file);
      valid = gtk_tree_model_iter_next ((GtkTreeModel*) priv->games_store, &iter);
    }
  }

  g_free (keep);

  if ((select) && (!found))
    select_first (self, TRUE);

  if ((path_a[0] != '\0') || (path_b[0] != '\0'))
    paned_list_show_screens (self, priv->showing_screens);
}


void
paned_list_set_favorites_mode (PanedList* self, gboolean b)
{
  g_return_if_fail (self != NULL);

  PanedListPrivate* priv = paned_list_get_instance_private (self);

  priv->favorites_mode = b;

  if (b)
    gtk_tree_view_column_set_title (priv->games_column, "Favorites");
}


void
paned_list_set_favorite_check (PanedList* self,
                               PanedListFavoriteCheck check,
                               gpointer user_data)
{
  g_return_if_fail (self != NULL);

  PanedListPrivate* priv = paned_list_get_instance_private (self);

  priv->favorite_check = check;
  priv->favorite_check_data = user_data;
}


static void
paned_list_favorite_add_activated (GtkMenuItem* sender,
                                   gpointer self)
{
  g_return_if_fail (self != NULL);
  g_return_if_fail (sender != NULL);

  PanedList* pl = self;

  const gchar* file = (const gchar*) g_object_get_data ((GObject*) sender, "mednaffe-favorite-file");

  if (file != NULL)
    g_signal_emit (pl, paned_list_signals[PANED_LIST_FAVORITE_ADD_SIGNAL], 0, file);
}


static void
paned_list_favorite_remove_activated (GtkMenuItem* sender,
                                      gpointer self)
{
  g_return_if_fail (self != NULL);
  g_return_if_fail (sender != NULL);

  PanedList* pl = self;

  const gchar* file = (const gchar*) g_object_get_data ((GObject*) sender, "mednaffe-favorite-file");

  if (file != NULL)
    g_signal_emit (pl, paned_list_signals[PANED_LIST_FAVORITE_REMOVE_SIGNAL], 0, file);
}


static gboolean
paned_list_button_pressed (GtkWidget* sender,
                           GdkEventButton* event,
                           gpointer self)
{
  g_return_val_if_fail (self != NULL, FALSE);
  g_return_val_if_fail (event != NULL, FALSE);

  if ((event->type != GDK_BUTTON_PRESS) || (event->button != 3))
    return FALSE;

  PanedList* pl = self;
  PanedListPrivate* priv = paned_list_get_instance_private (pl);

  GtkTreePath* path = NULL;

  if (!gtk_tree_view_get_path_at_pos (priv->treeview,
                                      (gint) event->x,
                                      (gint) event->y,
                                      &path, NULL, NULL, NULL))
    return FALSE;

  gtk_tree_selection_select_path (priv->games_selection, path);
  gtk_tree_path_free (path);

  GtkTreeIter iter;

  if (!gtk_tree_selection_get_selected (priv->games_selection, NULL, &iter))
    return FALSE;

  gchar* file = NULL;
  gtk_tree_model_get ((GtkTreeModel*) priv->games_store, &iter, 2, &file, -1);

  if ((file == NULL) || (file[0] == '\0'))
  {
    g_free (file);
    return FALSE;
  }

  GtkWidget* menu = gtk_menu_new ();
  g_object_ref_sink (menu);

  GtkWidget* item;

  if (priv->favorites_mode)
  {
    item = gtk_menu_item_new_with_label ("Remove from Favorites");
    g_signal_connect_object (item, "activate", (GCallback) paned_list_favorite_remove_activated, pl, 0);
  }
  else
  {
    gboolean is_favorite = (priv->favorite_check != NULL) ?
                           priv->favorite_check (file, priv->favorite_check_data) : FALSE;

    item = gtk_check_menu_item_new_with_label ("Add to Favorites");
    gtk_check_menu_item_set_active (GTK_CHECK_MENU_ITEM (item), is_favorite);

    /* A game is removed only from the Favorites tab. */
    gtk_widget_set_sensitive (item, !is_favorite);

    g_signal_connect_object (item, "activate", (GCallback) paned_list_favorite_add_activated, pl, 0);
  }

  g_object_set_data_full ((GObject*) item, "mednaffe-favorite-file", g_strdup (file), g_free);
  g_free (file);

  gtk_menu_shell_append (GTK_MENU_SHELL (menu), item);
  g_signal_connect (menu, "selection-done", (GCallback) gtk_widget_destroy, NULL);
  g_signal_connect (menu, "destroy", (GCallback) g_object_unref, NULL);

  gtk_widget_show_all (menu);
  gtk_menu_popup_at_pointer (GTK_MENU (menu), (GdkEvent*) event);

  return TRUE;
}


static gboolean
button_release (GtkWidget *widget,
                GdkEvent *event,
                gpointer self)
{
  g_return_val_if_fail (self != NULL, FALSE);

  PanedListPrivate* priv = paned_list_get_instance_private (self);

  GtkAllocation alloc;
  gtk_widget_get_allocation (widget, &alloc);

  g_signal_emit (self,
                 paned_list_signals[PANED_LIST_MOUSE_RELEASED_SIGNAL],
                 0,
                 (alloc.width - gtk_paned_get_position((GtkPaned*) self)),
                 (alloc.height - gtk_paned_get_position((GtkPaned*) priv->panedimage)));

  return FALSE;
}


static void
paned_list_finalize (GObject* obj)
{
  PanedList * self = G_TYPE_CHECK_INSTANCE_CAST (obj, paned_list_get_type(), PanedList);
  PanedListPrivate* priv = paned_list_get_instance_private (self);

  g_free (priv->filters);
  g_free (priv->selected);
  g_free (priv->selected_display);
  g_free (priv->screenshot_path_a);
  g_free (priv->screenshot_path_b);

  G_OBJECT_CLASS (paned_list_parent_class)->finalize (obj);
}


gboolean
paned_list_focus_changed (GtkWidget *widget,
                          GdkEvent *event,
                          gpointer self)
{

  if (((GdkEventFocus*)event)->in)
    g_signal_emit (self, paned_list_signals[PANED_LIST_FOCUS_SIGNAL], 0, TRUE);
  else
    g_signal_emit (self, paned_list_signals[PANED_LIST_FOCUS_SIGNAL], 0, FALSE);

  return FALSE;
}


PanedList*
paned_list_new (void)
{
  PanedList* self = (PanedList*) g_object_new (paned_list_get_type(), NULL);
  PanedListPrivate* priv = paned_list_get_instance_private (self);

  GtkScrolledWindow* scrolled;

  priv->showing_screens = TRUE;
  priv->filters_header = FALSE;
  priv->filters = g_strdup ("");
  priv->selected = NULL;
  priv->selected_display = NULL;
  priv->favorites_mode = FALSE;
  priv->favorite_check = NULL;
  priv->favorite_check_data = NULL;
  priv->screenshot_path_a = NULL;
  priv->screenshot_path_b = NULL;

  priv->games_store = gtk_list_store_new (3, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, -1);
  priv->treeview = (GtkTreeView*) gtk_tree_view_new_with_model ((GtkTreeModel*) priv->games_store);
  g_object_unref (priv->games_store);

  gtk_widget_set_name ((GtkWidget*) priv->treeview, "gamelist");

  priv->renderer = (GtkCellRenderer*) gtk_cell_renderer_text_new ();

  priv->games_column = gtk_tree_view_column_new_with_attributes ("Games", priv->renderer, "text", 0, NULL, NULL);

  gtk_tree_view_column_set_clickable (priv->games_column, TRUE);
  gtk_tree_view_column_set_sort_column_id (priv->games_column, 0);
  gtk_tree_view_insert_column (priv->treeview, priv->games_column, 0);

  priv->games_selection = gtk_tree_view_get_selection (priv->treeview);

  scrolled = (GtkScrolledWindow*) gtk_scrolled_window_new (NULL, NULL);
  gtk_container_add ((GtkContainer*) scrolled, (GtkWidget*) priv->treeview);
  gtk_paned_pack1 ((GtkPaned*) self, (GtkWidget*) scrolled, TRUE, TRUE);

  priv->panedimage = paned_image_new (GTK_ORIENTATION_VERTICAL);
  gtk_paned_pack2 ((GtkPaned*) self, (GtkWidget*) priv->panedimage, FALSE, TRUE);

  gtk_widget_show_all ((GtkWidget*) self);

  g_signal_connect_object ((GtkWidget*) priv->treeview,
                           "key-press-event",
                           (GCallback) paned_list_key_press,
                           self,
                           0);

  g_signal_connect_object (priv->treeview,
                           "row-activated",
                           (GCallback) paned_list_row_double_clicked,
                           self,
                           0);

  g_signal_connect_object ((GtkWidget*) priv->treeview,
                           "button-press-event",
                           (GCallback) paned_list_button_pressed,
                           self,
                           0);

  g_signal_connect_object (priv->treeview,
                           "focus-in-event",
                           (GCallback) paned_list_focus_changed,
                           self,
                           0);

  g_signal_connect_object (priv->treeview,
                           "focus-out-event",
                           (GCallback) paned_list_focus_changed,
                           self,
                           0);

  g_signal_connect_object ((GtkWidget*) self,
                           "button-release-event",
                           (GCallback) button_release,
                           self,
                           0);

  priv->handler_id = g_signal_connect_object (priv->games_selection,
                                              "changed",
                                              (GCallback) paned_list_selection_changed,
                                              self,
                                              0);

  return self;
}


static void
paned_list_init (PanedList* self)
{
}


static void
paned_list_class_init (PanedListClass* klass)
{
  G_OBJECT_CLASS (klass)->finalize = paned_list_finalize;

  paned_list_signals[PANED_LIST_FILLED_SIGNAL] = g_signal_new ("filled",
                                                               paned_list_get_type(),
                                                               G_SIGNAL_RUN_LAST,
                                                               0,
                                                               NULL,
                                                               NULL,
                                                               g_cclosure_marshal_VOID__INT,
                                                               G_TYPE_NONE,
                                                               1,
                                                               G_TYPE_INT);

  paned_list_signals[PANED_LIST_MOUSE_RELEASED_SIGNAL] = g_signal_new ("mouse-released",
                                                                       paned_list_get_type(),
                                                                       G_SIGNAL_RUN_LAST,
                                                                       0,
                                                                       NULL,
                                                                       NULL,
                                                                       g_cclosure_user_marshal_VOID__INT_INT,
                                                                       G_TYPE_NONE,
                                                                       2,
                                                                       G_TYPE_INT,
                                                                       G_TYPE_INT);

  paned_list_signals[PANED_LIST_ITEM_SELECTED_SIGNAL] = g_signal_new ("item-selected",
                                                                       paned_list_get_type(),
                                                                       G_SIGNAL_RUN_LAST,
                                                                       0,
                                                                       NULL,
                                                                       NULL,
                                                                       g_cclosure_marshal_VOID__STRING,
                                                                       G_TYPE_NONE,
                                                                       1,
                                                                       G_TYPE_STRING);

  paned_list_signals[PANED_LIST_LAUNCHED_SIGNAL] = g_signal_new ("launched",
                                                                  paned_list_get_type(),
                                                                  G_SIGNAL_RUN_LAST,
                                                                  0,
                                                                  NULL,
                                                                  NULL,
                                                                  g_cclosure_marshal_VOID__STRING,
                                                                  G_TYPE_NONE,
                                                                  1,
                                                                  G_TYPE_STRING);

  paned_list_signals[PANED_LIST_FOCUS_SIGNAL] = g_signal_new ("focus-changed",
                                                               paned_list_get_type(),
                                                               G_SIGNAL_RUN_LAST,
                                                               0,
                                                               NULL,
                                                               NULL,
                                                               g_cclosure_marshal_VOID__BOOLEAN,
                                                               G_TYPE_NONE,
                                                               1,
                                                               G_TYPE_BOOLEAN);

  paned_list_signals[PANED_LIST_FAVORITE_ADD_SIGNAL] = g_signal_new ("favorite-add",
                                                                     paned_list_get_type(),
                                                                     G_SIGNAL_RUN_LAST,
                                                                     0,
                                                                     NULL,
                                                                     NULL,
                                                                     g_cclosure_marshal_VOID__STRING,
                                                                     G_TYPE_NONE,
                                                                     1,
                                                                     G_TYPE_STRING);

  paned_list_signals[PANED_LIST_FAVORITE_REMOVE_SIGNAL] = g_signal_new ("favorite-remove",
                                                                        paned_list_get_type(),
                                                                        G_SIGNAL_RUN_LAST,
                                                                        0,
                                                                        NULL,
                                                                        NULL,
                                                                        g_cclosure_marshal_VOID__STRING,
                                                                        G_TYPE_NONE,
                                                                        1,
                                                                        G_TYPE_STRING);
}
