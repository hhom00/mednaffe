/*
 * inputprofiles.h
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


#ifndef __INPUTPROFILES_H__
#define __INPUTPROFILES_H__

#include <gtk/gtk.h>
#include "widgets/medwidget.h"

G_BEGIN_DECLS

typedef struct _InputProfiles InputProfiles;

InputProfiles* input_profiles_new (GHashTable* table);
void input_profiles_free (InputProfiles* self);

void input_profiles_load (InputProfiles* self, GKeyFile* key);
void input_profiles_save (InputProfiles* self, GKeyFile* key);

void input_profiles_attach_ui (InputProfiles* self, GtkWidget* root, const gchar* sys_name);
void input_profiles_detach_ui (InputProfiles* self);
void input_profiles_refresh_ui (InputProfiles* self);
void input_profiles_set_sensitive (InputProfiles* self, gboolean sensitive);
void input_profiles_set_suspended (InputProfiles* self, gboolean suspended);

void input_profiles_snapshot_base (InputProfiles* self);
void input_profiles_rebase (InputProfiles* self);

gboolean input_profiles_widget_modified (MedWidget* widget,
                                         const gchar* command,
                                         const gchar* value,
                                         gpointer user_data);

gchar** input_profiles_build_launch_args (InputProfiles* self);

G_END_DECLS

#endif
